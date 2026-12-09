/*
Copyright 2022 The Photon Authors

Licensed under the Apache License, Version 2.0 (the "License");
you may not use this file except in compliance with the License.
You may obtain a copy of the License at

    http://www.apache.org/licenses/LICENSE-2.0

Unless required by applicable law or agreed to in writing, software
distributed under the License is distributed on an "AS IS" BASIS,
WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
See the License for the specific language governing permissions and
limitations under the License.
*/

#include <memory>
#include <string>
#include <thread>
#include <vector>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <openssl/pem.h>
#include <openssl/ssl.h>
#include <photon/net/curl.h>
#include <photon/common/alog.h>
#include <photon/thread/thread11.h>
#include <photon/io/fd-events.h>
#include "../../test/gtest.h"
#include "cert-key.cpp"

using namespace photon;

// The smallest TLS server that can answer one HTTP/1.1 request. It runs on a
// plain std::thread on purpose: the connection has to stay established while
// the libcurl side shuts down, independently of how the vCPUs are scheduled.
static SSL_CTX* new_test_server_ctx() {
#if OPENSSL_VERSION_NUMBER < 0x10100000LL
    SSL_library_init();
    SSL_load_error_strings();
    SSL_CTX* ctx = SSL_CTX_new(SSLv23_server_method());
#else
    SSL_CTX* ctx = SSL_CTX_new(TLS_server_method());
#endif
    BIO* bio = BIO_new_mem_buf(cert_str, -1);
    auto cert = PEM_read_bio_X509(bio, nullptr, nullptr, nullptr);
    BIO_free(bio);
    bio = BIO_new_mem_buf(key_str, -1);
    auto pkey = PEM_read_bio_PrivateKey(bio, nullptr, nullptr,
                                        (void*)passphrase_str);
    BIO_free(bio);
    SSL_CTX_use_certificate(ctx, cert);
    SSL_CTX_use_PrivateKey(ctx, pkey);
    X509_free(cert);
    EVP_PKEY_free(pkey);
    // libcurl offers "http/1.1" via ALPN; keep the handshake alive by
    // accepting the list without selecting anything
    SSL_CTX_set_alpn_select_cb(
        ctx, [](SSL*, const unsigned char**, unsigned char*, const unsigned char*,
                unsigned int, void*) { return SSL_TLSEXT_ERR_NOACK; },
        nullptr);
    return ctx;
}

class StringStream {
    std::string s;

    public:
        std::string& str() {
            return s;
        }

        size_t write(void* c, size_t n) {
            LOG_DEBUG("CALL WRITE");
            s.append((char*)c, n);
            return n;
        }
};

TEST(cURL, feature) {
    if (photon::init(photon::INIT_EVENT_DEFAULT, photon::INIT_IO_LIBCURL))
        FAIL();
    DEFER(photon::fini());

    std::unique_ptr<net::cURL> client(new net::cURL());
    std::unique_ptr<StringStream> buffer(new StringStream());
    client->set_redirect(10).set_verbose(true);
    // for (int i=0;i<2;i++) {
        client->GET("http://github.com", buffer.get());
    // }
    LOG_INFO(buffer->str().c_str());
    buffer.reset();
    client.reset();
}

// A connection that outlives the request stays in libcurl's connection cache,
// and from curl 8 on curl_multi_cleanup() closes those connections itself,
// firing CURLMOPT_SOCKETFUNCTION (CURL_POLL_REMOVE) one last time. libcurl_fini()
// therefore has to release the poller after the cleanup returns; with the old
// order this test dies in sock_cb().
TEST(cURL, fini_with_cached_connection) {
    if (photon::init(photon::INIT_EVENT_DEFAULT, photon::INIT_IO_LIBCURL))
        FAIL();
    DEFER(photon::fini());

    // serve the connection from a plain blocking thread, so that it stays
    // established (and cached by libcurl) until libcurl_fini() is called
    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    ASSERT_GE(listen_fd, 0);
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    ASSERT_EQ(0, bind(listen_fd, (sockaddr*)&addr, sizeof(addr)));
    ASSERT_EQ(0, listen(listen_fd, 8));
    socklen_t addr_len = sizeof(addr);
    ASSERT_EQ(0, getsockname(listen_fd, (sockaddr*)&addr, &addr_len));

    auto ctx = new_test_server_ctx();
    ASSERT_NE(nullptr, ctx);
    std::thread server([listen_fd, ctx] {
        int fd = accept(listen_fd, nullptr, nullptr);
        if (fd < 0) return;
        auto ssl = SSL_new(ctx);
        SSL_set_fd(ssl, fd);
        if (SSL_accept(ssl) <= 0) return;
        char buf[4096];
        if (SSL_read(ssl, buf, sizeof(buf)) <= 0) return;
        static const char resp[] =
            "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok";
        SSL_write(ssl, resp, sizeof(resp) - 1);
        // deliberately neither SSL_free() nor close(): the connection must be
        // alive when the client side cleans up its connection cache
    });
    server.detach();

    char url[64];
    snprintf(url, sizeof(url), "https://127.0.0.1:%u/", ntohs(addr.sin_port));
    net::cURL client;
    client.set_cafile(nullptr).setopt(CURLOPT_SSL_VERIFYHOST, 0L);
    std::unique_ptr<StringStream> buffer(new StringStream());
    EXPECT_EQ(200, client.GET(url, buffer.get()));
}

int main(int argc, char** argv) {
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
