#include "quicknet/components/WebSocketServer.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <ixwebsocket/IXNetSystem.h>
#include <ixwebsocket/IXWebSocketServer.h>

#include <atomic>
#include <cstring>
#include <iostream>
#include <mutex>

namespace QNET
{
    namespace
    {
        std::once_flag g_ixNetInitFlag;

        void ensureNetSystemInitialized()
        {
            std::call_once(g_ixNetInitFlag, []() { ix::initNetSystem(); });
        }

        int pickEphemeralPort(const std::string &host)
        {
            ensureNetSystemInitialized();

            ix::socket_t fd = ::socket(AF_INET, SOCK_STREAM, 0);
#ifdef _WIN32
            if (fd == INVALID_SOCKET)
                return -1;
#else
            if (fd < 0)
                return -1;
#endif

            struct sockaddr_in addr;
            std::memset(&addr, 0, sizeof(addr));
            addr.sin_family = AF_INET;
            addr.sin_port = 0;

            std::string bindHost = (host.empty() || host == "0.0.0.0") ? "127.0.0.1" : host;
            if (ix::inet_pton(AF_INET, bindHost.c_str(), &addr.sin_addr) <= 0)
            {
                addr.sin_addr.s_addr = htonl(INADDR_ANY);
            }

            int boundPort = -1;
            if (::bind(fd, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr)) == 0)
            {
                socklen_t len = sizeof(addr);
                if (::getsockname(fd, reinterpret_cast<struct sockaddr *>(&addr), &len) == 0)
                {
                    boundPort = static_cast<int>(ix::network_to_host_short(addr.sin_port));
                }
            }

#ifdef _WIN32
            ::closesocket(fd);
#else
            ::close(fd);
#endif
            return boundPort;
        }
    } // namespace

    struct WebSocketServer::Impl
    {
        std::unique_ptr<ix::WebSocketServer> server;
        std::mutex stateMutex;
        std::unordered_map<ConnectionId, std::weak_ptr<ix::WebSocket>> idToSocket;
        std::atomic<ConnectionId> nextConnId{1};
        std::atomic<bool> running{false};
        std::atomic<int> port{0};

        std::mutex callbackMutex;
        OnOpenCallback onOpen;
        OnMessageCallback onMessage;
        OnCloseCallback onClose;
    };

    WebSocketServer::WebSocketServer() : m_impl(std::make_unique<Impl>()) {}

    WebSocketServer::~WebSocketServer() { Stop(); }

    void WebSocketServer::SetOnOpen(OnOpenCallback cb)
    {
        std::lock_guard<std::mutex> lock(m_impl->callbackMutex);
        m_impl->onOpen = std::move(cb);
    }

    void WebSocketServer::SetOnMessage(OnMessageCallback cb)
    {
        std::lock_guard<std::mutex> lock(m_impl->callbackMutex);
        m_impl->onMessage = std::move(cb);
    }

    void WebSocketServer::SetOnClose(OnCloseCallback cb)
    {
        std::lock_guard<std::mutex> lock(m_impl->callbackMutex);
        m_impl->onClose = std::move(cb);
    }

    bool WebSocketServer::Start(const std::string &host, int port)
    {
        if (m_impl->running.load())
            return true;

        ensureNetSystemInitialized();

        int actualPort = port;
        if (actualPort == 0)
        {
            actualPort = pickEphemeralPort(host);
            if (actualPort <= 0)
            {
                std::cerr << "[WebSocketServer] Failed to pick an ephemeral port." << std::endl;
                return false;
            }
        }

        auto srv = std::make_unique<ix::WebSocketServer>(actualPort, host);
        srv->disablePerMessageDeflate();

        Impl *implPtr = m_impl.get();

        // Note: In ixwebsocket v11.4.6, setOnConnectionCallback and setOnClientMessageCallback
        // are mutually exclusive. Register per-socket message callbacks inside setOnConnectionCallback.
        srv->setOnConnectionCallback(
            [implPtr](std::weak_ptr<ix::WebSocket> weakWs, std::shared_ptr<ix::ConnectionState>)
            {
                auto ws = weakWs.lock();
                if (!ws)
                    return;

                ConnectionId id = implPtr->nextConnId.fetch_add(1);
                {
                    std::lock_guard<std::mutex> lock(implPtr->stateMutex);
                    implPtr->idToSocket[id] = weakWs;
                }

                ws->setOnMessageCallback(
                    [implPtr, id](const ix::WebSocketMessagePtr &msg)
                    {
                        if (!msg)
                            return;

                        if (msg->type == ix::WebSocketMessageType::Open)
                        {
                            OpenInfo info;
                            info.id = id;
                            info.uri = msg->openInfo.uri;
                            for (const auto &kv : msg->openInfo.headers)
                            {
                                info.headers[kv.first] = kv.second;
                            }

                            OnOpenCallback cb;
                            {
                                std::lock_guard<std::mutex> lock(implPtr->callbackMutex);
                                cb = implPtr->onOpen;
                            }
                            if (cb)
                                cb(info);
                        }
                        else if (msg->type == ix::WebSocketMessageType::Message)
                        {
                            OnMessageCallback cb;
                            {
                                std::lock_guard<std::mutex> lock(implPtr->callbackMutex);
                                cb = implPtr->onMessage;
                            }
                            if (cb)
                                cb(id, msg->str);
                        }
                        else if (msg->type == ix::WebSocketMessageType::Close)
                        {
                            {
                                std::lock_guard<std::mutex> lock(implPtr->stateMutex);
                                implPtr->idToSocket.erase(id);
                            }

                            OnCloseCallback cb;
                            {
                                std::lock_guard<std::mutex> lock(implPtr->callbackMutex);
                                cb = implPtr->onClose;
                            }
                            if (cb)
                                cb(id);
                        }
                    });
            });

        auto listenResult = srv->listen();
        if (!listenResult.first)
        {
            std::cerr << "[WebSocketServer] Failed to listen on " << host << ":" << actualPort << " - "
                      << listenResult.second << std::endl;
            return false;
        }

        srv->start();
        m_impl->server = std::move(srv);
        m_impl->port.store(actualPort);
        m_impl->running.store(true);
        std::cout << "WebSocketServer listening on " << host << ":" << actualPort << std::endl;
        return true;
    }

    void WebSocketServer::Stop()
    {
        if (!m_impl)
            return;

        bool wasRunning = m_impl->running.exchange(false);
        std::unique_ptr<ix::WebSocketServer> srv = std::move(m_impl->server);
        if (srv)
        {
            srv->stop();
        }

        {
            std::lock_guard<std::mutex> lock(m_impl->stateMutex);
            m_impl->idToSocket.clear();
        }

        m_impl->port.store(0);
        if (wasRunning)
        {
            std::cout << "WebSocketServer stopped." << std::endl;
        }
    }

    bool WebSocketServer::IsRunning() const { return m_impl && m_impl->running.load(); }

    int WebSocketServer::GetPort() const { return m_impl ? m_impl->port.load() : 0; }

    bool WebSocketServer::SendText(ConnectionId id, const std::string &text)
    {
        std::shared_ptr<ix::WebSocket> ws;
        {
            std::lock_guard<std::mutex> lock(m_impl->stateMutex);
            auto it = m_impl->idToSocket.find(id);
            if (it == m_impl->idToSocket.end())
                return false;
            ws = it->second.lock();
        }
        if (!ws)
            return false;

        auto res = ws->sendText(text);
        return res.success;
    }

    void WebSocketServer::CloseConnection(ConnectionId id, uint16_t code, const std::string &reason)
    {
        std::shared_ptr<ix::WebSocket> ws;
        {
            std::lock_guard<std::mutex> lock(m_impl->stateMutex);
            auto it = m_impl->idToSocket.find(id);
            if (it == m_impl->idToSocket.end())
                return;
            ws = it->second.lock();
        }
        if (ws)
        {
            ws->close(code, reason);
        }
    }
} // namespace QNET
