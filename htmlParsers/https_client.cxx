/*
 * File: https_client.cxx
 * Author: praveen
 * Created: 2026-06-05 01:46:32
 * Copyright (c) 2026 DATANEXT SYSTEMS PRIVATE LIMITED, Bengaluru, India.
 *
 * $Log: https_client.cxx,v $
 * Revision 1.1  2026/06/04 20:20:00  praveen
 * Initial revision
 *
 */

// http_client.cpp
#include <iostream>
#include <string>
#include <cstring>
#include <vector>
#include <algorithm>
#include <netdb.h>
#include <unistd.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <cerrno>

#include <openssl/ssl.h>
#include <openssl/err.h>

struct UrlParts {
    std::string scheme;
    std::string host;
    std::string port; // as string, e.g. "80" or "443"
    std::string path;
};

bool starts_with(const std::string &s, const std::string &prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

UrlParts parse_url(const std::string &raw) {
    // Basic URL parsing: scheme://host[:port]/path
    // Not a full RFC parser but robust for common URLs.
    std::string url = raw;
    UrlParts p;
    p.port = "";
    p.path = "/";

    // scheme
    auto pos = url.find("://");
    if (pos != std::string::npos) {
        p.scheme = url.substr(0, pos);
        url = url.substr(pos + 3);
    } else {
        // default to http if no scheme
        p.scheme = "http";
    }

    // find path
    pos = url.find('/');
    std::string hostport;
    if (pos != std::string::npos) {
        hostport = url.substr(0, pos);
        p.path = url.substr(pos);
        if (p.path.empty()) p.path = "/";
    } else {
        hostport = url;
        p.path = "/";
    }

    // If host is IPv6 literal like [::1]:8080
    if (!hostport.empty() && hostport.front() == '[') {
        auto endBracket = hostport.find(']');
        if (endBracket == std::string::npos) {
            throw std::runtime_error("Invalid IPv6 host format");
        }
        p.host = hostport.substr(1, endBracket - 1);
        if (endBracket + 1 < hostport.size() && hostport[endBracket + 1] == ':') {
            p.port = hostport.substr(endBracket + 2);
        }
    } else {
        // split host and optional port
        auto colon = hostport.find(':');
        if (colon != std::string::npos) {
            p.host = hostport.substr(0, colon);
            p.port = hostport.substr(colon + 1);
        } else {
            p.host = hostport;
        }
    }

    // default ports
    if (p.port.empty()) {
        if (p.scheme == "https") p.port = "443";
        else p.port = "80";
    }

    // normalize scheme to lowercase
    std::transform(p.scheme.begin(), p.scheme.end(), p.scheme.begin(), ::tolower);

    if (p.host.empty()) throw std::runtime_error("Empty host in URL");

    return p;
}

void init_openssl() {
    SSL_load_error_strings();
    OpenSSL_add_ssl_algorithms();
}

void cleanup_openssl() {
    EVP_cleanup();
}

SSL_CTX* create_ssl_ctx() {
    const SSL_METHOD *method = TLS_client_method();
    SSL_CTX *ctx = SSL_CTX_new(method);
    if (!ctx) throw std::runtime_error("Unable to create SSL context");
    // Use default verification paths
    SSL_CTX_set_default_verify_paths(ctx);
    SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, nullptr);
    return ctx;
}

int tcp_connect(const std::string &host, const std::string &port, struct addrinfo **out_res = nullptr) {
    struct addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    struct addrinfo *res = nullptr;
    int rc = getaddrinfo(host.c_str(), port.c_str(), &hints, &res);
    if (rc != 0) {
        std::string err = "getaddrinfo: ";
        err += gai_strerror(rc);
        throw std::runtime_error(err);
    }

    int sockfd = -1;
    for (struct addrinfo *rp = res; rp != nullptr; rp = rp->ai_next) {
        sockfd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (sockfd < 0) continue;
        if (connect(sockfd, rp->ai_addr, rp->ai_addrlen) == 0) {
            if (out_res) *out_res = res;
            else freeaddrinfo(res);
            return sockfd;
        }
        close(sockfd);
        sockfd = -1;
    }

    freeaddrinfo(res);
    throw std::runtime_error(std::string("connect: ") + strerror(errno));
}

ssize_t socket_send_all(int sockfd, const char *buf, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(sockfd, buf + sent, len - sent, 0);
        if (n <= 0) return n;
        sent += n;
    }
    return (ssize_t)sent;
}

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::cerr << "Usage: " << argv[0] << " <URL>\n";
        return 1;
    }

    try {
        UrlParts u = parse_url(argv[1]);

        bool use_tls = (u.scheme == "https");

        SSL_CTX *ctx = nullptr;
        SSL *ssl = nullptr;
        int sockfd = -1;

        if (use_tls) {
            init_openssl();
            ctx = create_ssl_ctx();
        }

        // Connect TCP
        sockfd = tcp_connect(u.host, u.port);

        if (use_tls) {
            ssl = SSL_new(ctx);
            if (!ssl) throw std::runtime_error("SSL_new failed");
            SSL_set_tlsext_host_name(ssl, u.host.c_str()); // SNI
            SSL_set_fd(ssl, sockfd);
            if (SSL_connect(ssl) <= 0) {
                long err = ERR_get_error();
                std::string msg = "SSL_connect failed: ";
                msg += ERR_error_string(err, nullptr);
                throw std::runtime_error(msg);
            }
            // verify certificate (optional: check result)
            long verify_res = SSL_get_verify_result(ssl);
            if (verify_res != X509_V_OK) {
                std::cerr << "Warning: certificate verification failed: " << X509_verify_cert_error_string(verify_res) << "\n";
            }
        }

        // Build request (HTTP/1.1 with Connection: close)
        std::string request = "GET " + u.path + " HTTP/1.1\r\n";
        request += "Host: " + u.host + "\r\n";
        request += "User-Agent: simple-cpp-client/1.0\r\n";
        request += "Accept: */*\r\n";
        request += "Connection: close\r\n\r\n";

        // Send request
        if (use_tls) {
            int written = SSL_write(ssl, request.c_str(), (int)request.size());
            if (written <= 0) {
                throw std::runtime_error("SSL_write failed");
            }
        } else {
            if (socket_send_all(sockfd, request.c_str(), request.size()) <= 0) {
                throw std::runtime_error("send failed");
            }
        }

        // Receive and print response
        const size_t BUF_SIZE = 8192;
        std::vector<char> buf(BUF_SIZE);
        if (use_tls) {
            int n;
            while ((n = SSL_read(ssl, buf.data(), (int)buf.size())) > 0) {
                std::cout.write(buf.data(), n);
            }
            if (n < 0) {
                int err = SSL_get_error(ssl, n);
                if (err != SSL_ERROR_ZERO_RETURN) {
                    throw std::runtime_error("SSL_read error");
                }
            }
        } else {
            ssize_t n;
            while ((n = recv(sockfd, buf.data(), buf.size(), 0)) > 0) {
                std::cout.write(buf.data(), n);
            }
            if (n < 0) {
                throw std::runtime_error(std::string("recv failed: ") + strerror(errno));
            }
        }

        // Cleanup
        if (ssl) {
            SSL_shutdown(ssl);
            SSL_free(ssl);
        }
        if (ctx) {
            SSL_CTX_free(ctx);
            cleanup_openssl();
        }
        if (sockfd >= 0) close(sockfd);

    } catch (const std::exception &ex) {
        std::cerr << "Error: " << ex.what() << "\n";
        return 1;
    }

    return 0;
}
