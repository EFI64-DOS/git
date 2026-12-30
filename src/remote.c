// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-or-later
// Git remote helper for public smart HTTPS protocol v2 upload-pack.
#include <edos_tls.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <strings.h>
#include "http_parse.h"

static char host[256], path[1024];
static char *reply;
static void fatal(const char *msg) {
    fprintf(stderr,"git-remote-https: %s\n",msg);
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
static size_t rpc(const char *data,size_t len) {
    char req[OS_TLS_MAX_REQUEST+1];
    int n=snprintf(req,sizeof req,
        "%s %s/%s HTTP/1.1\r\nHost: %s\r\nUser-Agent: git/2.98\r\n"
        "Git-Protocol: version=2\r\nConnection: close\r\n%sContent-Length: %zu\r\n\r\n",
        data?"POST":"GET",path,data?"git-upload-pack":"info/refs?service=git-upload-pack",host,
        data?"Content-Type: application/x-git-upload-pack-request\r\nAccept: application/x-git-upload-pack-result\r\n":"",len);
    if(n<0 || (size_t)n+len>OS_TLS_MAX_REQUEST) fatal("request exceeds TLS limit");
    if(len) memcpy(req+n,data,len);
    ssize_t got=edos_tls_exchange(host,443,req,n+len,reply,OS_TLS_MAX_RESPONSE);
    if(got<0) fatal(strerror(errno));
    char *p=reply,*end=p+got,*h=line(&p,end);
    if(!h || (strncmp(h,"HTTP/1.1 200 ",13) && strncmp(h,"HTTP/1.0 200 ",13)))
        fatal(h?h:"invalid HTTP status");
    int chunked=0,known=0;
    size_t size=0;
    while((h=line(&p,end)) && *h) {
        char *v=strchr(h,':');
        if(!v) fatal("invalid HTTP header");
        *v++=0;
        v+=strspn(v," \t");
        if(!strcasecmp(h,"Content-Length") && (known++ || !number(v,10,&size))) fatal("invalid response length");
        if(!strcasecmp(h,"Transfer-Encoding") && (chunked++ || strcasecmp(v,"chunked"))) fatal("invalid transfer encoding");
    }
    if(!h || (known && (chunked || size!=(size_t)(end-p)))) fatal("invalid HTTP body");
    if(chunked) {
        ssize_t decoded=chunks(reply,p,end);
        if(decoded<0) fatal("malformed chunked response");
        return decoded;
    }
    memmove(reply,p,end-p);
    return end-p;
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
    if(argc!=3 || strncmp(argv[2],"https://",8)) fatal("expected HTTPS repository URL");
    const char *url=argv[2]+8,*slash=strchr(url,'/');
    if(!slash || slash==url || slash-url>=sizeof host || strlen(slash)>=sizeof path) fatal("invalid repository URL");
    for(const unsigned char *p=(const unsigned char *)url;*p;p++)
        if(*p<=32 || *p>=127 || strchr("@\\:?#",*p)) fatal("expected a public HTTPS URL on port 443");
    memcpy(host,url,slash-url);
    strcpy(path,slash);
    size_t len=strlen(path);
    while(len && path[len-1]=='/') path[--len]=0;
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
