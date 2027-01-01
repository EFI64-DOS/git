// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-or-later
// Git remote helper for public smart HTTP and HTTPS protocol v2 upload-pack.
#include <edos_tls.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <strings.h>
#include <poll.h>
#include <os_api.h>
#include "http_parse.h"

static char host[256], path[1024];
static int secure;
static char *reply;
static void fatal(const char *msg) {
    fprintf(stderr,"git-remote: %s\n",msg);
    exit(1);
}
static void send_bytes(const char *p,size_t n) {
    while (n) {
        ssize_t k=write(1,p,n);
        if(k<0 && errno==EINTR) continue;
        if(k<=0) fatal("pipe write failed");
        p+=k;
        n-=k;
    }
}
static void parse_url(const char *url) {
    if(!strncmp(url,"https://",8)) { secure=1; url+=8; }
    else if(!strncmp(url,"http://",7)) { secure=0; url+=7; }
    else fatal("expected HTTP or HTTPS repository URL");
    const char *slash=strchr(url,'/');
    if(!slash || slash==url || (size_t)(slash-url)>=sizeof host || strlen(slash)>=sizeof path)
        fatal("invalid repository URL");
    for(const unsigned char *p=(const unsigned char *)url;*p;p++)
        if(*p<=32 || *p>=127 || strchr("@\\:?#",*p)) fatal("expected a public repository URL");
    memcpy(host,url,slash-url);
    host[slash-url]=0;
    strcpy(path,slash);
    size_t len=strlen(path);
    while(len>1 && path[len-1]=='/') path[--len]=0;
}
static ssize_t exchange_http(const char *request,size_t size) {
    OsInet net={.operation=OS_DNS,.buffer=(uintptr_t)host};
    if(efi64dos_syscall(SYS_INET,0,(uintptr_t)&net,0)<0)
        fatal("HTTP DNS lookup failed");
    net.operation=OS_TCP;
    net.port=80;
    int fd=efi64dos_syscall(SYS_INET,0,(uintptr_t)&net,0);
    if(fd<0) fatal("HTTP connection failed");
    size_t sent=0;
    while(sent<size) {
        struct pollfd p={.fd=fd,.events=POLLOUT};
        if(poll(&p,1,30000)<=0 || (p.revents&(POLLERR|POLLHUP|POLLNVAL)))
            { close(fd); fatal("HTTP connection timed out"); }
        ssize_t n=write(fd,request+sent,size-sent);
        if(n<0 && errno==EINTR) continue;
        if(n<0 && errno==EAGAIN) continue;
        if(n<=0) { close(fd); fatal("HTTP request failed"); }
        sent+=(size_t)n;
    }
    size_t used=0;
    for(;;) {
        struct pollfd p={.fd=fd,.events=POLLIN};
        if(poll(&p,1,30000)<=0 || (p.revents&(POLLERR|POLLNVAL)))
            { close(fd); fatal("HTTP response timed out"); }
        ssize_t n=read(fd,reply+used,OS_TLS_MAX_RESPONSE-used);
        if(n<0 && errno==EINTR) continue;
        if(n<0 && errno==EAGAIN) continue;
        if(n<0) { close(fd); fatal("HTTP response failed"); }
        if(!n) break;
        used+=(size_t)n;
        if(used==OS_TLS_MAX_RESPONSE) { close(fd); fatal("HTTP response too large"); }
    }
    close(fd);
    return (ssize_t)used;
}
static size_t rpc(const char *data,size_t len) {
    for(unsigned redirects=0;redirects<4;redirects++) {
    char req[OS_TLS_MAX_REQUEST+1];
    int n=snprintf(req,sizeof req,
        "%s %s/%s HTTP/1.1\r\nHost: %s\r\nUser-Agent: git/2.98\r\n"
        "Git-Protocol: version=2\r\nConnection: close\r\n%sContent-Length: %zu\r\n\r\n",
        data?"POST":"GET",path,data?"git-upload-pack":"info/refs?service=git-upload-pack",host,
        data?"Content-Type: application/x-git-upload-pack-request\r\nAccept: application/x-git-upload-pack-result\r\n":"",len);
    if(n<0 || (size_t)n+len>OS_TLS_MAX_REQUEST) fatal("request exceeds TLS limit");
    if(len) memcpy(req+n,data,len);
    ssize_t got=secure?edos_tls_exchange(host,443,req,n+len,reply,OS_TLS_MAX_RESPONSE):
        exchange_http(req,n+len);
    if(got<0) fatal(strerror(errno));
    char *p=reply,*end=p+got,*h=line(&p,end);
    if(!h) fatal("invalid HTTP status");
    int ok=!strncmp(h,"HTTP/1.1 200 ",13) || !strncmp(h,"HTTP/1.0 200 ",13);
    int redirect=!strncmp(h,"HTTP/1.1 301 ",13) || !strncmp(h,"HTTP/1.1 302 ",13) ||
        !strncmp(h,"HTTP/1.1 307 ",13) || !strncmp(h,"HTTP/1.1 308 ",13) ||
        !strncmp(h,"HTTP/1.0 301 ",13) || !strncmp(h,"HTTP/1.0 302 ",13);
    char location[1280]={0};
    int chunked=0,known=0;
    size_t size=0;
    while((h=line(&p,end)) && *h) {
        char *v=strchr(h,':');
        if(!v) fatal("invalid HTTP header");
        *v++=0;
        v+=strspn(v," \t");
        if(!strcasecmp(h,"Location") && strlen(v)<sizeof location) strcpy(location,v);
        if(!strcasecmp(h,"Content-Length") && (known++ || !number(v,10,&size))) fatal("invalid response length");
        if(!strcasecmp(h,"Transfer-Encoding") && (chunked++ || strcasecmp(v,"chunked"))) fatal("invalid transfer encoding");
    }
    if(!h) fatal("invalid HTTP headers");
    if(redirect && location[0]) {
        char *suffix=strstr(location,"/info/refs?service=git-upload-pack");
        if(!suffix) suffix=strstr(location,"/git-upload-pack");
        if(suffix) *suffix=0;
        parse_url(location);
        continue;
    }
    if(!ok) fatal("HTTP server rejected Git request");
    if(known && (chunked || size!=(size_t)(end-p))) fatal("invalid HTTP body");
    if(chunked) {
        ssize_t decoded=chunks(reply,p,end);
        if(decoded<0) fatal("malformed chunked response");
        return decoded;
    }
    memmove(reply,p,end-p);
    return end-p;
    }
    fatal("too many HTTP redirects");
    return 0;
}
static void transfer(void) {
    size_t n=rpc(NULL,0);
    const char banner[]="001e# service=git-upload-pack\n0000";
    if(n>=sizeof banner-1 && !memcmp(reply,banner,sizeof banner-1)) {
        n-=sizeof banner-1;
        memmove(reply,reply+sizeof banner-1,n);
    }
    if(n<14 || memcmp(reply,"000eversion 2\n",14)) fatal("server did not advertise Git protocol v2");
    send_bytes("\n",1);
    send_bytes(reply,n);
    for(;;) {
        char buf[OS_TLS_MAX_REQUEST+1];
        size_t used=0;
        for(;;) {
            if(used+4>sizeof buf) fatal("packet exceeds TLS limit");
            size_t k=fread(buf+used,1,4,stdin);
            if(!k && !used && feof(stdin)) return;
            if(k!=4) fatal("short packet");
            char hex[5]={0};
            memcpy(hex,buf+used,4);
            used+=4;
            size_t len;
            if(!number(hex,16,&len)) fatal("bad packet length");
            if(!len) break;
            if(len==1) continue;
            if(len<4 || len-4>sizeof buf-used) fatal("invalid packet or request too large");
            if(fread(buf+used,1,len-4,stdin)!=len-4) fatal("short packet body");
            used+=len-4;
        }
        n=rpc(buf,used);
        send_bytes(reply,n);
        send_bytes("0002",4);
    }
}
int main(int argc,char **argv) {
    if(argc!=3) fatal("expected repository URL");
    parse_url(argv[2]);
    reply=malloc(OS_TLS_MAX_RESPONSE);
    if(!reply) fatal("out of memory");
    char cmd[256];
    while(fgets(cmd,sizeof cmd,stdin)) {
        if(!strcmp(cmd,"capabilities\n")) {
            const char caps[]="stateless-connect\n\n";
            send_bytes(caps,sizeof caps-1);
        } else if(!strcmp(cmd,"stateless-connect git-upload-pack\n")) {
            transfer();
            break;
        } else if(!strcmp(cmd,"\n")) break;
        else fatal("only protocol v2 fetch is supported");
    }
    free(reply);
    return 0;
}
