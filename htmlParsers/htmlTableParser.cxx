/*
 * File: htmlTableParser.cxx
 * Author: praveen
 * Created: 2026-06-04 01:11:03
 * Copyright (c) 2026 praveen (praveen.prasad@live.in), Bengaluru, India.
 *
 * $Log: htmlTableParser.cxx,v $
 * Revision 1.7  2026/06/21 08:29:45  praveen
 * Added build information for MacOS and example use cases
 *
 * Revision 1.6  2026/06/19 14:23:43  praveen
 * Added information that was used to build on MacOS platform when openssl libs were installed using homebrew.
 *
 * Revision 1.5  2026/06/09 19:55:04  praveen
 * Added support for the location printing for the received character
 *
 * Revision 1.4  2026/06/09 18:58:27  praveen
 * Added code to parse multiple tables on a page
 *
 * Revision 1.3  2026/06/09 18:46:35  praveen
 * Prints the data character each rows.
 *
 * Revision 1.2  2026/06/05 22:26:09  praveen
 * Added methds to connect the server over TLS too.
 *
 * Revision 1.1  2026/06/03 21:44:15  praveen
 * Initial revision
 *
 */
/* INFO: To build use following
**  c++ htmlTableParser.cxx \
**  -I$(brew --prefix openssl@3)/include \
**  -L$(brew --prefix openssl@3)/lib \
**  -Wl,-rpath,$(brew --prefix openssl@3)/lib \
**  -lssl -lcrypto -o https_client


**  c++ htmlTableParser.cxx \
**  -I$(brew --prefix openssl@3)/include \
**  -L$(brew --prefix openssl@3)/lib \
**  -I$(brew --prefix ncurses)/include \
**  -L$(brew --prefix ncurses)/lib \
**  -Wl,-rpath,$(brew --prefix openssl@3)/lib, $(brew --prefix ncurses)/lib \
**  -lssl -lcrypto -o https_client
**
**
**  Example usage:
**  1) ./https_client https://docs.google.com/document/d/e/2PACX-1vTMOmshQe8YvaRXi6gEPKKlsC6UpFJSMAk4mQjLm_u1gmHdVVTaeh7nBNFBRlui0sTZ-snGwZM4DBCT/pub
**
**  2) ./https_client https://docs.google.com/document/d/e/2PACX-1vSvM5gDlNvt7npYHhp_XfsJvuntUhq184By5xO_pA4b_gCWeXb6dM6ZxwN8rE6S4ghUsCj2VKR21oEP/pub
**
**
*/

#include <iostream>
#include <string>
#include <cstring>
#include <vector>
#include <algorithm>
#include <regex>
#include <iomanip>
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

UrlParts parse_url(const std::string &raw) {
  std::string url = raw;
  UrlParts p;
  p.port = "";
  p.path = "/";

  auto pos = url.find("://");
  if (pos != std::string::npos) {
    p.scheme = url.substr(0, pos);
    url = url.substr(pos + 3);
  } else {
    p.scheme = "http";
  }

  pos = url.find('/');
  std::string hostport;
  if (pos != std::string::npos) {
    hostport = url.substr(0, pos);
    p.path = url.substr(pos);
    if (p.path.empty())
      p.path = "/";
  } else {
    hostport = url;
    p.path = "/";
  }

  if (!hostport.empty() && hostport.front() == '[') {
    auto endBracket = hostport.find(']');
    if (endBracket == std::string::npos)
      throw std::runtime_error("Invalid IPv6 host format");
    p.host = hostport.substr(1, endBracket - 1);
    if (endBracket + 1 < hostport.size() && hostport[endBracket + 1] == ':')
      p.port = hostport.substr(endBracket + 2);
  } else {
    auto colon = hostport.find(':');
    if (colon != std::string::npos) {
      p.host = hostport.substr(0, colon);
      p.port = hostport.substr(colon + 1);
    } else {
      p.host = hostport;
    }
  }

  if (p.port.empty()) {
    if (p.scheme == "https")
      p.port = "443";
    else
      p.port = "80";
  }

  std::transform(p.scheme.begin(), p.scheme.end(), p.scheme.begin(), ::tolower);
  if (p.host.empty())
    throw std::runtime_error("Empty host in URL");
  return p;
}

// Moves the console cursor to the specified (x, y) coordinates
void gotoxy(int x, int y) {
  // Using ANSI escape codes (supported by most modern terminals, including Windows 10+)
  std::cout << "\033[" << y << ";" << x << "H";
}

void printAt(int x, int y, const std::string &utf8Text = " ") {
  std::cout << "\033[" << y << ";" << x << "H"
            << utf8Text
            << std::flush;
}

std::string
trim(const std::string &value) {
  const auto begin = value.find_first_not_of(" \t\r\n");
  if (begin == std::string::npos)
    return "";

  const auto end = value.find_last_not_of(" \t\r\n");
  return value.substr(begin, end - begin + 1);
}

std::vector<std::vector<std::string>>
parseTableRows(const std::string &tableHtml) {
  std::regex rowRe(R"(<tr[^>]*>([\s\S]*?)</tr>)",
                   std::regex::icase);

  std::regex cellRe(R"(<t[dh][^>]*>([\s\S]*?)</t[dh]>)",
                    std::regex::icase);

  std::vector<std::vector<std::string>> rows;
  auto rowBegin =
    std::sregex_iterator(tableHtml.begin(), tableHtml.end(), rowRe);
  auto rowEnd = std::sregex_iterator();

  for (auto rowIt = rowBegin;
       rowIt != rowEnd;
       ++rowIt) {
    std::vector<std::string> row;
    std::string rowHtml = (*rowIt)[1];
    auto cellBegin = std::sregex_iterator(rowHtml.begin(), rowHtml.end(), cellRe);

    for (auto cellIt = cellBegin;
         cellIt != std::sregex_iterator();
         ++cellIt) {
      std::string cell = (*cellIt)[1];
      cell = std::regex_replace(cell, std::regex(R"(<[^>]+>)"), "");
      row.push_back(trim(cell));
    }

    if (!row.empty())
      rows.push_back(std::move(row));
  }

  return rows;
}

std::vector<std::vector<std::string>>
removeHeader(const std::vector<std::vector<std::string>> &rows) {
  if (rows.size() <= 1)
    return {};

  return std::vector<std::vector<std::string>>(rows.begin() + 1, rows.end());
}

bool validate(const std::vector<std::string> &row) {
  if (row.size() != 3)
    return false;

  return row[0] == "x-coordinate" &&
         row[1] == "Character" &&
         row[2] == "y-coordinate";
}

void printTable(const std::vector<std::vector<std::string>> &rows) {
  struct Placement {
    int x;
    int y;
    std::string value;
  };

  std::vector<Placement> placements;
  int maxX = -1;
  int maxY = -1;

  for (const auto &row : rows) {
    if (row.size() < 3)
      continue;

    int x = 0;
    int y = 0;
    try {
      x = std::stoi(row[0]);
      y = std::stoi(row[2]);
    } catch (const std::exception &) {
      continue;
    }

    if (x < 0 || y < 0)
      continue;

    std::string value = row[1].empty() ? " " : row[1];
    placements.push_back({x, y, value});
    maxX = std::max(maxX, x);
    maxY = std::max(maxY, y);
  }

  if (placements.empty()) {
    std::cout << '\n';
    return;
  }

  std::vector<std::vector<std::string>> canvas(
    static_cast<size_t>(maxY + 1),
    std::vector<std::string>(static_cast<size_t>(maxX + 1), " "));

  for (const auto &placement : placements)
    canvas[static_cast<size_t>(placement.y)][static_cast<size_t>(placement.x)] = placement.value;

  for (const auto &line : canvas) {
    for (const auto &cell : line)
      std::cout << cell;
    std::cout << '\n';
  }
}

std::vector<std::string> extractHtmlTables(const std::string &html) {
  std::vector<std::string> tables;
  size_t searchPos = 0;

  while (true) {
    size_t tableStart = html.find("<table", searchPos);
    if (tableStart == std::string::npos)
      break;

    size_t tableEnd = html.find("</table>", tableStart);
    if (tableEnd == std::string::npos)
      break;

    tableEnd += sizeof("</table>") - 1;
    tables.emplace_back(html.substr(tableStart, tableEnd - tableStart));
    searchPos = tableEnd;
  }
  return tables;
}

void init_openssl() {
  SSL_load_error_strings();
  OpenSSL_add_ssl_algorithms();
}

void cleanup_openssl() {
  EVP_cleanup();
}

SSL_CTX *create_ssl_ctx() {
  const SSL_METHOD *method = TLS_client_method();
  SSL_CTX *ctx = SSL_CTX_new(method);
  if (!ctx)
    throw std::runtime_error("Unable to create SSL context");
  SSL_CTX_set_default_verify_paths(ctx);
  SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, nullptr);
  return ctx;
}

int tcp_connect(const std::string &host, const std::string &port) {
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
    if (sockfd < 0)
      continue;
    if (connect(sockfd, rp->ai_addr, rp->ai_addrlen) == 0) {
      freeaddrinfo(res);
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
    if (n <= 0)
      return n;
    sent += n;
  }
  return (ssize_t)sent;
}

int main(int argc, char *argv[]) {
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

    sockfd = tcp_connect(u.host, u.port);

    if (use_tls) {
      ssl = SSL_new(ctx);
      if (!ssl)
        throw std::runtime_error("SSL_new failed");
      SSL_set_tlsext_host_name(ssl, u.host.c_str()); // SNI
      SSL_set_fd(ssl, sockfd);
      if (SSL_connect(ssl) <= 0) {
        long err = ERR_get_error();
        std::string msg = "SSL_connect failed: ";
        msg += ERR_error_string(err, nullptr);
        throw std::runtime_error(msg);
      }
      long verify_res = SSL_get_verify_result(ssl);
      if (verify_res != X509_V_OK) {
        std::cerr << "Warning: certificate verification failed: "
                  << X509_verify_cert_error_string(verify_res) << "\n";
      }
    }

    std::string request = "GET " + u.path + " HTTP/1.1\r\n";
    request += "Host: " + u.host + "\r\n";
    request += "User-Agent: simple-cpp-client/1.0\r\n";
    request += "Accept: */*\r\n";
    request += "Connection: close\r\n\r\n";

    if (use_tls) {
      int written = SSL_write(ssl, request.c_str(), (int)request.size());
      if (written <= 0)
        throw std::runtime_error("SSL_write failed");
    } else {
      if (socket_send_all(sockfd, request.c_str(), request.size()) <= 0)
        throw std::runtime_error("send failed");
    }

    // --- Collect response into a std::string (no printing) ---
    std::string response;
    response.reserve(16 * 1024); // optional: reserve some space

    const size_t BUF_SIZE = 8192;
    std::vector<char> tmp(BUF_SIZE);

    if (use_tls) {
      int n;
      while ((n = SSL_read(ssl, tmp.data(), (int)tmp.size())) > 0) {
        response.append(tmp.data(), static_cast<size_t>(n));
      }
      if (n < 0) {
        int err = SSL_get_error(ssl, n);
        if (err != SSL_ERROR_ZERO_RETURN)
          throw std::runtime_error("SSL_read error");
      }
    } else {
      ssize_t n;
      while ((n = recv(sockfd, tmp.data(), tmp.size(), 0)) > 0) {
        response.append(tmp.data(), static_cast<size_t>(n));
      }
      if (n < 0)
        throw std::runtime_error(std::string("recv failed: ") + strerror(errno));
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
    if (sockfd >= 0)
      close(sockfd);

    // At this point the entire response is in `response` (std::string).
    // We can pass on the `response` to our table parser functions to get coordinates.
    auto tables = extractHtmlTables(response);
    if (tables.empty()) {
      std::cout << "No tables found.\n";
      return 0;
    }

    for (size_t tableIndex = 0;
         tableIndex < tables.size();
         ++tableIndex) {
      std::cout << "----- Table " << tableIndex + 1 << " -----\n";

      auto rows = parseTableRows(tables[tableIndex]);
      if (rows.empty()) {
        std::cout << "Table has no rows.\n";
        continue;
      }

      const auto &header = rows.front();
      if (!validate(header)) {
        std::cout << "Table is invalid.\n";
        continue;
      }

      auto dataRows = removeHeader(rows);
      printTable(dataRows);
    }
  } catch (const std::exception &ex) {
    std::cerr << "Error: " << ex.what() << "\n";
    return 1;
  }
  return 0;
}
