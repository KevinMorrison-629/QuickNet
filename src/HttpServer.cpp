#include "quicknet/components/HttpServer.h"

namespace QNET
{
    HttpServer::HttpServer()
    {
        m_server = std::make_unique<httplib::Server>();
        // Increase worker pool so long-lived SSE streams never starve regular REST requests.
        m_server->new_task_queue = [] { return new httplib::ThreadPool(64); };

        // Set up a default error handler (preserve handler-supplied bodies such as JSON errors)
        m_server->set_error_handler(
            [](const httplib::Request &req, httplib::Response &res)
            {
                if (!res.body.empty())
                {
                    return;
                }
                std::cerr << "[HTTP ERROR] Status: " << res.status << " for " << req.method << " " << req.path << std::endl;
                const char *fmt = "<h1>Error %d</h1><p>%s</p>";
                char buf[BUFSIZ];
                snprintf(buf, sizeof(buf), fmt, res.status, httplib::status_message(res.status));
                res.set_content(buf, "text/html");
            });

        // Set up a default logger to print requests to the console
        m_server->set_logger(
            [](const Request &req, const Response &res)
            { std::cout << req.method << " " << req.remote_addr << " " << req.path << " -> " << res.status << std::endl; });

        // Handle Expect: 100-continue to avoid potential 501 Not Implemented errors
        m_server->set_expect_100_continue_handler(
            [](const httplib::Request &req, httplib::Response &res)
            {
                return 100; // Continue
            });

        // Set up CORS headers by default for web development
        m_server->set_default_headers({
            {"Access-Control-Allow-Origin", "*"},
            {"Access-Control-Allow-Methods", "POST, GET, OPTIONS, PUT, DELETE, PATCH"},
            {"Access-Control-Allow-Headers", "Content-Type, Authorization, X-Requested-With, Accept"},
            {"Access-Control-Expose-Headers", "Content-Disposition, Content-Length, Content-Type"},
            {"Access-Control-Max-Age", "3600"},
        });

        m_server->Options(".*",
                          [](const httplib::Request &req, httplib::Response &res)
                          {
                              res.status = 204; // No Content
                          });
    }

    HttpServer::~HttpServer() { Stop(); }

    void HttpServer::Get(const std::string &path, Handler handler)
    {
        if (m_server)
        {
            m_server->Get(path_to_regex(path), handler);
        }
    }

    void HttpServer::Post(const std::string &path, Handler handler)
    {
        if (m_server)
        {
            m_server->Post(path_to_regex(path), handler);
        }
    }

    void HttpServer::Put(const std::string &path, Handler handler)
    {
        if (m_server)
        {
            m_server->Put(path_to_regex(path), handler);
        }
    }

    void HttpServer::Delete(const std::string &path, Handler handler)
    {
        if (m_server)
        {
            m_server->Delete(path_to_regex(path), handler);
        }
    }

    bool HttpServer::ServeStaticFiles(const std::string &mount_point, const std::string &dir_path)
    {
        auto res = m_server->set_mount_point(mount_point.c_str(), dir_path.c_str());
        if (!res)
        {
            std::cerr << "Error: The directory '" << dir_path << "' for static files could not be found." << std::endl;
            return false;
        }
        std::cout << "Serving static files from '" << dir_path << "' at URL '" << mount_point << "'." << std::endl;
        return true;
    }

    void HttpServer::Run(uint16_t port) { Run("0.0.0.0", port); }

    void HttpServer::Run(const std::string &host, uint16_t port)
    {
        std::cout << "HTTP Server starting on " << host << ":" << port << "..." << std::endl;
        if (!m_server->listen(host, port))
        {
            log_message("Failed to bind to " + host + ":" + std::to_string(port));
            throw std::runtime_error("Server could not listen on the specified port.");
        }
    }

    int HttpServer::BindToAnyPort(const std::string &host)
    {
        if (!m_server)
            return -1;
        return m_server->bind_to_any_port(host);
    }

    bool HttpServer::ListenAfterBind()
    {
        if (!m_server)
            return false;
        return m_server->listen_after_bind();
    }

    bool HttpServer::IsRunning() const { return m_server && m_server->is_running(); }

    void HttpServer::Stop()
    {
        if (m_server && m_server->is_running())
        {
            m_server->stop();
            std::cout << "HTTP Server stopped." << std::endl;
        }
    }

    void HttpServer::log_message(const std::string &msg) { std::cerr << "ERROR: " << msg << std::endl; }

    // This helper function converts a path with :params into a regular expression
    // that httplib can use to capture the parameters.
    // Example: "/api/collection/:userId" becomes "/api/collection/([^/]+)"
    std::string HttpServer::path_to_regex(const std::string &path)
    {
        std::regex pattern(":([a-zA-Z0-9_]+)");
        return std::regex_replace(path, pattern, "([^/]+)");
    }
} // namespace QNET