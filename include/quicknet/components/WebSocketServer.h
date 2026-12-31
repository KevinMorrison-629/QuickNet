#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>

namespace QNET
{
    /// @brief Thread-safe WebSocket server wrapper around ix::WebSocketServer.
    /// @details Uses Pimpl so ixwebsocket and Windows socket headers never leak
    /// into consumers (preventing header ordering conflicts with cpp-httplib).
    class WebSocketServer
    {
    public:
        using ConnectionId = uint64_t;

        struct OpenInfo
        {
            ConnectionId id = 0;
            std::string uri;
            std::unordered_map<std::string, std::string> headers;
        };

        using OnOpenCallback = std::function<void(const OpenInfo &)>;
        using OnMessageCallback = std::function<void(ConnectionId, const std::string &)>;
        using OnCloseCallback = std::function<void(ConnectionId)>;

        WebSocketServer();
        ~WebSocketServer();

        WebSocketServer(const WebSocketServer &) = delete;
        WebSocketServer &operator=(const WebSocketServer &) = delete;

        void SetOnOpen(OnOpenCallback cb);
        void SetOnMessage(OnMessageCallback cb);
        void SetOnClose(OnCloseCallback cb);

        /// @brief Starts listening for WebSocket connections on host:port.
        /// @details Passing port == 0 picks an available ephemeral port and stores it for GetPort().
        bool Start(const std::string &host, int port);

        /// @brief Stops the WebSocket server and closes active connections.
        void Stop();

        bool IsRunning() const;
        int GetPort() const;

        bool SendText(ConnectionId id, const std::string &text);
        void CloseConnection(ConnectionId id, uint16_t code = 1000, const std::string &reason = "");

    private:
        struct Impl;
        std::unique_ptr<Impl> m_impl;
    };
} // namespace QNET
