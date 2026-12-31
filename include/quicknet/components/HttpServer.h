#pragma once

#include "httplib.h"

#include <functional>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

namespace QNET
{
    // Define handlers using the underlying httplib types
    using Request = httplib::Request;
    using Response = httplib::Response;
    using Handler = std::function<void(const Request &, Response &)>;

    /// @brief Manages a simple, high-level HTTP server.
    /// @details This class provides a wrapper around the cpp-httplib library
    /// to simplify the creation of HTTP endpoints for web services or APIs.
    class HttpServer
    {
    public:
        /// @brief Constructs an HttpServer instance.
        /// @details Initializes the underlying httplib::Server and sets up default
        /// handlers for logging requests and formatting error responses.
        HttpServer();

        /// @brief Destructor for the HttpServer.
        /// @details Ensures the server is stopped cleanly upon object destruction.
        ~HttpServer();

        // Prevent copying and assignment
        HttpServer(const HttpServer &) = delete;
        HttpServer &operator=(const HttpServer &) = delete;

        /// @brief Registers a handler for HTTP GET requests on a specific path.
        /// @param path The URL path to handle (e.g., "/").
        /// @param handler The function to execute when a request matches the path.
        void Get(const std::string &path, Handler handler);

        /// @brief Registers a handler for HTTP POST requests on a specific path.
        /// @param path The URL path to handle (e.g., "/api/submit").
        /// @param handler The function to execute when a request matches the path.
        void Post(const std::string &path, Handler handler);

        void Put(const std::string &path, Handler handler);

        void Delete(const std::string &path, Handler handler);

        /// @brief Sets a directory to be served as static files.
        /// @param mount_point The URL path to serve from (e.g., "/").
        /// @param dir_path The local filesystem path to the files (e.g., "../frontend/build").
        /// @return True on success, false on failure.
        bool ServeStaticFiles(const std::string &mount_point, const std::string &dir_path);

        /// @brief Starts the server and listens for connections on the specified port.
        /// @details This is a blocking call that will run until Stop() is called or the program is terminated.
        /// @param port The port number to listen on.
        void Run(uint16_t port);

        /// @brief Starts the server and listens for connections on the specified host and port.
        /// @param host The host/interface to bind to (e.g., "0.0.0.0" or "127.0.0.1").
        /// @param port The port number to listen on.
        void Run(const std::string &host, uint16_t port);

        /// @brief Binds the server socket to an available ephemeral port on the given host.
        /// @return The assigned port number on success, or -1 on failure.
        int BindToAnyPort(const std::string &host = "127.0.0.1");

        /// @brief Begins accepting connections after BindToAnyPort() succeeds.
        /// @details This is a blocking call that runs until Stop() is called.
        bool ListenAfterBind();

        /// @brief Returns true if the server is currently running and accepting requests.
        bool IsRunning() const;

        /// @brief Stops the HTTP server if it is running.
        void Stop();

    private:
        /// @brief Logs an error message to the standard error stream.
        /// @param msg The message to log.
        void log_message(const std::string &msg);

        /// @brief Convert a path with :params into a regular expression that httplib can use to capture the parameters.
        /// Example: "/api/collection/:userId" becomes "/api/collection/([^/]+)"
        /// @param path path (optionally with :params)
        /// @return regular expression conversion of the path
        std::string path_to_regex(const std::string &path);

        /// @brief The underlying httplib server instance.
        /// @details std::unique_ptr is used to manage its lifetime.
        std::unique_ptr<httplib::Server> m_server;
    };
} // namespace QNET