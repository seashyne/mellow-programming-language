#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET mellow_socket_t;
#define MELLOW_INVALID_SOCKET INVALID_SOCKET
#define mellow_close_socket closesocket
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
typedef int mellow_socket_t;
#define MELLOW_INVALID_SOCKET (-1)
#define mellow_close_socket close
#endif

#include "mellowrt.h"
#include "mellowrt_server.h"
#include "mellowrt_syscalls.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mellowrt_server_json.inc"

static void send_all(mellow_socket_t client, const char *data, size_t len)
{
    size_t sent = 0;
    while (sent < len) {
        size_t chunk = len - sent;
        if (chunk > 65536u) chunk = 65536u;
        {
            int n = (int)send(client, data + sent, (int)chunk, 0);
            if (n <= 0) break;
            sent += (size_t)n;
        }
    }
}

static void send_response(mellow_socket_t client, int status, const char *content_type, const char *body, size_t body_len)
{
    char safe_ct[128];
    char head[512];
    size_t i = 0, w = 0;
    const char *ct = (content_type && *content_type) ? content_type : "text/plain; charset=utf-8";
    /* Strip CR/LF to prevent HTTP response header injection. */
    while (ct[i] && w + 1 < sizeof(safe_ct)) {
        if (ct[i] != '\r' && ct[i] != '\n') safe_ct[w++] = ct[i];
        ++i;
    }
    safe_ct[w] = '\0';
    {
        int n = snprintf(head, sizeof(head),
            "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %lu\r\nConnection: close\r\n\r\n",
            status, reason_phrase(status), safe_ct, (unsigned long)body_len);
        if (n > 0) send_all(client, head, (size_t)n < sizeof(head) ? (size_t)n : sizeof(head) - 1);
    }
    if (body_len) send_all(client, body, body_len);
}

static int parse_content_length(const char *headers, size_t headers_len, size_t *out)
{
    const char *p = headers;
    const char *end = headers + headers_len;
    *out = 0;
    while (p < end) {
        const char *line_end = memchr(p, '\n', (size_t)(end - p));
        size_t line_len = line_end ? (size_t)(line_end - p) : (size_t)(end - p);
        if (line_len >= 15) {
            static const char key[] = "content-length:";
            size_t k;
            int eq = 1;
            for (k = 0; k < 15; ++k) {
                if (tolower((unsigned char)p[k]) != key[k]) { eq = 0; break; }
            }
            if (eq) {
                size_t pos = 15, val = 0;
                while (pos < line_len && (p[pos] == ' ' || p[pos] == '\t')) ++pos;
                if (pos >= line_len || !isdigit((unsigned char)p[pos])) return 0;
                while (pos < line_len && isdigit((unsigned char)p[pos])) {
                    size_t digit = (size_t)(p[pos] - '0');
                    if (val > (SERVER_MAX_REQUEST_BYTES - digit) / 10u) return -1;
                    val = val * 10u + digit;
                    ++pos;
                }
                *out = val;
                return 1;
            }
        }
        if (!line_end) break;
        p = line_end + 1;
    }
    return 1;
}

static void handle_client(mellow_socket_t client, const MNativeProgram *native)
{
    SBuf reqbuf = {0};
    char chunk[4096];
    const char *header_end = NULL;
    size_t header_bytes = 0, content_len = 0;
    int headers_done = 0;
    char method[16] = "GET", target[4096] = "/", path[4096] = "/", query[4096] = "";
    char *sp1, *sp2, *q;
    MValue req;
    SBuf out = {0};
    int status = 500;
    const char *content_type = "text/plain; charset=utf-8";

#ifdef _WIN32
    {
        DWORD timeout_ms = (DWORD)(SERVER_RECV_TIMEOUT_SEC * 1000);
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout_ms, sizeof(timeout_ms));
    }
#else
    {
        struct timeval tv;
        tv.tv_sec = SERVER_RECV_TIMEOUT_SEC;
        tv.tv_usec = 0;
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    }
#endif

    while (1) {
        int got = (int)recv(client, chunk, sizeof(chunk), 0);
        if (got <= 0) break;
        if (reqbuf.len + (size_t)got > SERVER_MAX_REQUEST_BYTES) {
            send_response(client, 413, "text/plain; charset=utf-8", "payload too large", 17);
            free(reqbuf.data);
            mellow_close_socket(client);
            return;
        }
        if (!sbuf_add(&reqbuf, chunk, (size_t)got)) {
            free(reqbuf.data);
            mellow_close_socket(client);
            return;
        }
        if (!headers_done) {
            header_end = strstr(reqbuf.data, "\r\n\r\n");
            if (header_end) {
                int cl_rc;
                headers_done = 1;
                header_bytes = (size_t)(header_end - reqbuf.data);
                cl_rc = parse_content_length(reqbuf.data, header_bytes, &content_len);
                if (cl_rc < 0) {
                    send_response(client, 413, "text/plain; charset=utf-8", "payload too large", 17);
                    free(reqbuf.data);
                    mellow_close_socket(client);
                    return;
                }
                if (cl_rc == 0) {
                    send_response(client, 400, "text/plain; charset=utf-8", "invalid content-length", 22);
                    free(reqbuf.data);
                    mellow_close_socket(client);
                    return;
                }
                if (header_bytes + 4u + content_len > SERVER_MAX_REQUEST_BYTES) {
                    send_response(client, 413, "text/plain; charset=utf-8", "payload too large", 17);
                    free(reqbuf.data);
                    mellow_close_socket(client);
                    return;
                }
            }
        }
        if (headers_done && reqbuf.len >= header_bytes + 4u + content_len) break;
    }
    if (!reqbuf.data || reqbuf.len == 0) {
        free(reqbuf.data);
        mellow_close_socket(client);
        return;
    }
    if (!headers_done) {
        send_response(client, 400, "text/plain; charset=utf-8", "bad request", 11);
        free(reqbuf.data);
        mellow_close_socket(client);
        return;
    }
    sp1 = strchr(reqbuf.data, ' ');
    if (sp1 && (size_t)(sp1 - reqbuf.data) < header_bytes) {
        size_t n = (size_t)(sp1 - reqbuf.data);
        if (n >= sizeof(method)) n = sizeof(method) - 1;
        memcpy(method, reqbuf.data, n);
        method[n] = '\0';
        sp2 = strchr(sp1 + 1, ' ');
        if (sp2 && (size_t)(sp2 - reqbuf.data) < header_bytes) {
            n = (size_t)(sp2 - (sp1 + 1));
            if (n >= sizeof(target)) n = sizeof(target) - 1;
            memcpy(target, sp1 + 1, n);
            target[n] = '\0';
        }
    }
    snprintf(path, sizeof(path), "%s", target);
    q = strchr(path, '?');
    if (q) { *q = '\0'; snprintf(query, sizeof(query), "%s", q + 1); }
    {
        const char *body_ptr = reqbuf.data + header_bytes + 4u;
        size_t body_avail = reqbuf.len > header_bytes + 4u ? reqbuf.len - (header_bytes + 4u) : 0;
        if (body_avail > content_len) body_avail = content_len;
        req = make_request(method, path, query, "");
        if (req.tag == MVAL_MAP && body_avail > 0) {
            mvalue_free(&req.as.map.values[3]);
            req.as.map.values[3] = owned_str(body_ptr, body_avail);
        }
    }
    run_app(native, &req, &out, &status, &content_type);
    send_response(client, status, content_type, out.data ? out.data : "", out.len);
    free(out.data);
    free(reqbuf.data);
    mvalue_free(&req);
    mellow_close_socket(client);
}

int mellowrt_server_cli(int argc, char **argv)
{
    const char *cmd=argc>=3?argv[2]:NULL;
    const char *file=argc>=4?argv[3]:NULL;
    const char *host=arg_value(argc,argv,"--host");
    const char *port_s=arg_value(argc,argv,"--port");
    int port=port_s?atoi(port_s):8787;
    MNativeProgram native;
    char error[512]={0};
    mellow_socket_t server_fd;
    struct sockaddr_in addr;
#ifdef _WIN32
    WSADATA wsa;
    if(WSAStartup(MAKEWORD(2,2),&wsa)!=0){fprintf(stderr,"server: WSAStartup failed\n");return 1;}
#endif
    if(!cmd||strcmp(cmd,"serve")||!file){fprintf(stderr,"usage: %s server serve <file.mellow> [--host 127.0.0.1] [--port 8787]\n",argv[0]);return 2;}
    if(!host)host="127.0.0.1";
    if(!mellow_compile_file(file,&native,error,sizeof(error))){
        fprintf(stderr,"%s\n",error[0]?error:"server: compile failed");
        return 1;
    }
    server_fd=socket(AF_INET,SOCK_STREAM,0);
    if(server_fd==MELLOW_INVALID_SOCKET){fprintf(stderr,"server: socket failed\n");mellow_native_program_free(&native);return 1;}
    {
        int reuse=1;
        setsockopt(server_fd,SOL_SOCKET,SO_REUSEADDR,(const char*)&reuse,sizeof(reuse));
    }
    memset(&addr,0,sizeof(addr));
    addr.sin_family=AF_INET;
    addr.sin_port=htons((unsigned short)port);
    addr.sin_addr.s_addr=inet_addr(host);
    if(bind(server_fd,(struct sockaddr*)&addr,sizeof(addr))<0){fprintf(stderr,"server: bind failed\n");mellow_close_socket(server_fd);mellow_native_program_free(&native);return 1;}
    if(listen(server_fd,16)<0){fprintf(stderr,"server: listen failed\n");mellow_close_socket(server_fd);mellow_native_program_free(&native);return 1;}
    printf("Mellow native server running: http://%s:%d\n",host,port);
    fflush(stdout);
    while(1){
        mellow_socket_t client=accept(server_fd,NULL,NULL);
        if(client==MELLOW_INVALID_SOCKET)break;
        handle_client(client,&native);
    }
    mellow_close_socket(server_fd);
    mellow_native_program_free(&native);
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}
