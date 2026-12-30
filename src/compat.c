// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-or-later
#include <edos_syscall.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <unistd.h>
#include <utime.h>
#include <time.h>
#include <arpa/inet.h>

uint16_t htons(uint16_t n) { return __builtin_bswap16(n); }
uint16_t ntohs(uint16_t n) { return __builtin_bswap16(n); }
int getpagesize(void) { return 4096; }
int getrlimit(int kind, struct rlimit *r) {
    if (kind != RLIMIT_NOFILE) { errno=ENOTSUP; return -1; }
    r->rlim_cur=r->rlim_max=OS_FD_LIMIT;
    return 0;
}
static mode_t mask=022;
mode_t umask(mode_t next) {
    mode_t old=mask;
    mask=next&0777;
    return old;
}
int edos_git_open(const char *name,int flags,...) {
    if (!(flags&O_CREAT)) return open(name,flags);
    va_list ap;
    va_start(ap,flags);
    int mode=va_arg(ap,int);
    va_end(ap);
    return open(name,flags,mode&~mask);
}
int edos_git_mkdir(const char *name,mode_t mode) { return mkdir(name,mode&~mask); }
ssize_t pread(int fd,void *buf,size_t n,off_t pos) {
    off_t old=lseek(fd,0,SEEK_CUR);
    if(old<0 || lseek(fd,pos,SEEK_SET)<0) return -1;
    ssize_t ret=read(fd,buf,n);
    int saved=errno;
    if(lseek(fd,old,SEEK_SET)<0) return -1;
    errno=saved;
    return ret;
}
extern int edos_mtime(int,uint64_t);
int utime(const char *path,const struct utimbuf *t) {
    int fd=open(path,O_RDONLY);
    if(fd<0) return -1;
    int rc=edos_mtime(fd,t?t->modtime:time(NULL));
    int saved=errno;
    close(fd);
    errno=saved;
    return rc;
}
char *mkdtemp(char *path) {
    char *end=path+strlen(path);
    if(end-path<6 || strcmp(end-6,"XXXXXX")) { errno=EINVAL; return NULL; }
    for(int i=0;i<256;i++) {
        strcpy(end-6,"XXXXXX");
        if(!*mktemp(path)) return NULL;
        if(!mkdir(path,0700)) return path;
        if(errno!=EEXIST) return NULL;
    }
    errno=EEXIST;
    return NULL;
}
static int run(int search,const char *path,const char *first,va_list ap) {
    char *args[128];
    args[0]=(char *)first;
    for(unsigned i=1;i<128;i++) {
        args[i]=va_arg(ap,char *);
        if(!args[i]) return search?execvp(path,args):execv(path,args);
    }
    errno=E2BIG;
    return -1;
}
#define EXEC(name,search) int name(const char *path,const char *arg,...) { \
    va_list ap; va_start(ap,arg); int ret=run(search,path,arg,ap); va_end(ap); return ret; }
EXEC(execl,0)
EXEC(execlp,1)
FILE *freopen(const char *path,const char *mode,FILE *stream) {
    if (!path || *mode!='w') { errno=ENOTSUP; return NULL; }
    if(fflush(stream)) return NULL;
    int fd=open(path,O_WRONLY|O_CREAT|O_TRUNC,0666&~mask);
    if(fd<0) return NULL;
    int rc=dup2(fd,fileno(stream));
    if(fd!=fileno(stream)) close(fd);
    if(rc<0) return NULL;
    clearerr(stream);
    return stream;
}
// Unsupported optional OS facilities must report failure to Git.
int symlink(const char *a,const char *b) { errno=ENOTSUP; return -1; }
int statvfs(const char *p,struct statvfs *out) { errno=ENOTSUP; return -1; }
int shutdown(int fd,int how) { errno=ENOTSOCK; return -1; }
pid_t setsid(void) { errno=ENOTSUP; return -1; }
char *getpass(const char *p) { errno=ENOTSUP; return NULL; }
int setitimer(int which,const struct itimerval *v,struct itimerval *old) { errno=ENOTSUP; return -1; }
unsigned alarm(unsigned sec) { errno=ENOTSUP; return 0; }
