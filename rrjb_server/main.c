//
//  main.c
//  rrjb
//
//  Created by tihmstar on 09.11.26.
//
#ifdef HAVE_CONFIG_H
#   include <config.h>
#endif //HAVE_CONFIG_H

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <stdint.h>
#include <sys/stat.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <errno.h>
#include <stdarg.h>
#include <string.h>
#include <stdbool.h>
#include <fcntl.h>
#include <dirent.h>

//BEGIN libgeneral
#define cassure(a) do{ if ((a) == 0){err=__LINE__; goto error;} }while(0)
#define cretassure(cond, errstr ...) do{ if ((cond) == 0){err=__LINE__;error(errstr); goto error;} }while(0)
#define creterror(estr ...) do{error(estr);err=__LINE__; goto error; }while(0)
#define safeFree(ptr) ({if (ptr) {free(ptr); ptr=0;}})
#define safeFreeCustom(ptr,func) ({if (ptr) {func(ptr); ptr=0;}})
#define safeFreeConst(ptr) ({if(ptr){void *fbuf = (void*)ptr;ptr = 0; free(fbuf);}})
#define safeClose(fd) ({if (fd != -1) {close(fd); fd=-1;}})
//END libgeneral

typedef  void *posix_spawnattr_t;
typedef  void *posix_spawn_file_actions_t;
int posix_spawn(pid_t *, const char *,const posix_spawn_file_actions_t *,const posix_spawnattr_t *,char *const __argv[],char *const __envp[]);
int posix_spawn_file_actions_destroy(posix_spawn_file_actions_t *);
int posix_spawn_file_actions_init(posix_spawn_file_actions_t *);
int posix_spawn_file_actions_adddup2(posix_spawn_file_actions_t *, int,int);

#ifdef DEBUG
int debug(const char *str, ...){
    int ret = 0;
    char *buf = NULL;
    va_list ap;
    va_start(ap, str);
    vasprintf(&buf, str, ap);
    va_end(ap);
    ret = printf("[DEBUG] %s\n",buf);
    safeFree(buf);
    return ret;
}
#else
#define debug(a...)
#endif

int info(const char *str, ...){
    int ret = 0;
    char *buf = NULL;
    va_list ap;
    va_start(ap, str);
    vasprintf(&buf, str, ap);
    va_end(ap);
    ret = printf("%s\n",buf);
    safeFree(buf);
    return ret;
}

int warning(const char *str, ...){
    int ret = 0;
    char *buf = NULL;
    va_list ap;
    va_start(ap, str);
    vasprintf(&buf, str, ap);
    va_end(ap);
    ret = printf("[WARNING] %s\n",buf);
    safeFree(buf);
    return ret;
}

int error(const char *str, ...){
    int ret = 0;
    char *buf = NULL;
    va_list ap;
    va_start(ap, str);
    vasprintf(&buf, str, ap);
    va_end(ap);
    ret = printf("[ERROR] %s\n",buf);
    safeFree(buf);
    return ret;
}

void remove_recursive(const char *path_){
    int err = 0;
    struct stat fst = {};        
    if (lstat(path_, &fst) != 0) return;
    DIR *d = NULL;
    char *path = strdup(path_);

    struct dirent *dir = NULL;
    size_t pathlen = strlen(path_);

    //path exists
    if (S_ISDIR(fst.st_mode)) {
        //is directory
        if (path[pathlen-1] != '/') {
          pathlen += 1;
          path = realloc(path, pathlen+1);
          path[pathlen-1] = '/';
          path[pathlen] = '\0';
        }

        {
            cretassure(d = opendir(path), "Failed to open dir with err=%d (%s), but dir does exists",errno,strerror(errno));            
            while ((dir = readdir(d))) { //remove all subdirs and files
                if (strcmp(dir->d_name, ".") == 0 || strcmp(dir->d_name, "..") == 0) {
                    continue;
                }
                size_t newpathlen = pathlen + 1 + strlen(dir->d_name);
                char *newpath = malloc(newpathlen);
                snprintf(newpath, newpathlen, "%s%s",path,dir->d_name);
                remove_recursive(newpath);
                free(newpath);
            }
        }
        debug("rmdir=%s",path);
        cretassure(!rmdir(path) || errno == ENOENT, "failed to remove dir '%s' with err=%d (%s)",path,errno,strerror(errno));
    }else{
        debug("remove=%s",path);
        cretassure(!remove(path) || errno == ENOENT, "failed to remove file '%s' with err=%d (%s)",path,errno,strerror(errno));
    }
error:
    safeFree(path);
    safeFreeCustom(d, closedir);
}

void *echoserver(void *arg){
    int err = 0;
    int serverfd = 0;
    struct sockaddr_in servaddr = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = htonl(INADDR_ANY),
        .sin_port = htons(4444)
    };

    cretassure((serverfd = socket(AF_INET, SOCK_STREAM, 0))>0, "Failed to creat server socket");
    debug("[Echo] Socket ok");

    cretassure(!(err = bind(serverfd, (struct sockaddr*)&servaddr, sizeof(servaddr))), "Failed to bind socket with error=%d errno=%d (%s)",err,errno,strerror(errno));
    debug("[Echo] Bind ok");

    cretassure(!(err = listen(serverfd, 100)), "Failed to listen on socket with error=%d errno=%d (%s)",err,errno,strerror(errno));
    debug("[Echo] Listen ok");

    while (true) {
        int connfd = 0;
        struct sockaddr_in client = {};
        ssize_t len = 0;
        char buf[0x100] = {};
        cretassure((connfd = accept(serverfd, (struct sockaddr*)&client, (socklen_t*)&len))>0, "Failed to accept client");
        info("Accepted client connection!");
        while ((len = read(connfd, buf, sizeof(buf)-1)) > 0) {
            printf("received: %.*s",(int)len,buf);
            write(connfd, buf, len);
        }
        info("Client disconnected");
        safeClose(connfd);
    }

error:
    if (err) {
        debug("failed to start echoserver with error=%d",err);
    }
    return NULL;
}

int run(const char *cmd, const char * const *args, int waitForResult, int stdout_redirect){
    int pid = 0;
    int retval = 0;
    char printbuf[0x1000] = {};
    posix_spawn_file_actions_t action;
    posix_spawn_file_actions_init(&action);
    for (const char * const *a = args; *a; a++) {
        size_t csize = strlen(printbuf);
        if (csize >= sizeof(printbuf)) break;
        snprintf(printbuf+csize,sizeof(printbuf)-csize, "%s ",*a);
    }
    if (stdout_redirect != -1){
        posix_spawn_file_actions_adddup2(&action, stdout_redirect, STDOUT_FILENO);
        posix_spawn_file_actions_adddup2(&action, stdout_redirect, STDERR_FILENO);
    }
    retval = posix_spawn(&pid, cmd, &action, NULL, (char *const*)args, NULL);
    posix_spawn_file_actions_destroy(&action);
    info("Execting: %s (posix_spawn returned: %d)",printbuf,retval);
    if (waitForResult) {
        int pidret = 0;
        info("waiting for '%s' to finish...",printbuf);
        retval = waitpid(pid, &pidret, 0);
        info("waitpid for '%s' returned: %d",printbuf,retval);
        return pidret;
    }
    return retval;
}

void *execserver(void *arg){
    int err = 0;
    int serverfd = 0;
    struct sockaddr_in servaddr = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = htonl(INADDR_ANY),
        .sin_port = htons(5555)
    };

    cretassure((serverfd = socket(AF_INET, SOCK_STREAM, 0))>0, "Failed to creat server socket");
    debug("[Exec] Socket ok");

    cretassure(!(err = bind(serverfd, (struct sockaddr*)&servaddr, sizeof(servaddr))), "Failed to bind socket with error=%d errno=%d (%s)",err,errno,strerror(errno));
    debug("[Exec] Bind ok");

    cretassure(!(err = listen(serverfd, 100)), "Failed to listen on socket with error=%d errno=%d (%s)",err,errno,strerror(errno));
    debug("[Exec] Listen ok");

    while (true) {
        int connfd = 0;
        struct sockaddr_in client = {};
        ssize_t len = 0;
        char buf[0x100];
        cretassure((connfd = accept(serverfd, (struct sockaddr*)&client, (socklen_t*)&len))>0, "Failed to accept client");
        info("Exec: Accepted client connection!");
        while ((len = read(connfd, buf, sizeof(buf))) > 0) {
            if (buf[len-1] == '\n'){
                buf[len-1] = 0;
                len--;
            }
            printf("Executing: %.*s",(int)len,buf);
            const char *argv[10] = {};
            int args = 0;
            argv[0] = strtok(buf, " ");
            for (args = 1; args<9; args++) {
                if (!(argv[args] = strtok(NULL, " "))) break;
            }
            run(argv[0],argv, 0, connfd);
            memset(buf, 0, sizeof(buf));
        }
        info("Exec: Client disconnected");
        safeClose(connfd);
    }

error:
    if (err) {
        debug("failed to start execserver with error=%d",err);
    }
    return NULL;
}

void *readserver(void *arg){
    int err = 0;
    int serverfd = 0;
    struct sockaddr_in servaddr = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = htonl(INADDR_ANY),
        .sin_port = htons(5556)
    };

    cretassure((serverfd = socket(AF_INET, SOCK_STREAM, 0))>0, "Failed to creat server socket");
    debug("[Read] Socket ok");

    cretassure(!(err = bind(serverfd, (struct sockaddr*)&servaddr, sizeof(servaddr))), "Failed to bind socket with error=%d errno=%d (%s)",err,errno,strerror(errno));
    debug("[Read] Bind ok");

    cretassure(!(err = listen(serverfd, 100)), "Failed to listen on socket with error=%d errno=%d (%s)",err,errno,strerror(errno));
    debug("[Read] Listen ok");

    while (true) {
        int connfd = -1;
        struct sockaddr_in client = {};
        ssize_t len = 0;
        ssize_t curlen = 0;
        char buf[0x100];
        cretassure((connfd = accept(serverfd, (struct sockaddr*)&client, (socklen_t*)&len))>0, "Failed to accept client");
        info("Read: Accepted client connection!");
        len = 0;
        while (len < sizeof(buf) && (curlen = read(connfd, &buf[len], 1)) == 1){
            if (buf[len] == '\n') break;
            if (buf[len] == '\r') break;
            len += curlen;
        }
        {
            buf[len] = 0;
            printf("Reading file: %s",buf);
            int fd = open(buf, O_RDONLY);
            if (fd != -1){
                while ((len = read(fd, buf, sizeof(buf))) > 0) {
                    if (write(connfd, buf, len) != len) break;
                }
                close(fd); fd = -1;
            }
        }
        info("Read: Client disconnected");
        safeClose(connfd);
    }

error:
    if (err) {
        debug("failed to start readserver with error=%d",err);
    }
    return NULL;
}

void *writeserver(void *arg){
    int err = 0;
    int serverfd = 0;
    struct sockaddr_in servaddr = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = htonl(INADDR_ANY),
        .sin_port = htons(5557)
    };

    cretassure((serverfd = socket(AF_INET, SOCK_STREAM, 0))>0, "Failed to creat server socket");
    debug("[Write] Socket ok");

    cretassure(!(err = bind(serverfd, (struct sockaddr*)&servaddr, sizeof(servaddr))), "Failed to bind socket with error=%d errno=%d (%s)",err,errno,strerror(errno));
    debug("[Write] Bind ok");

    cretassure(!(err = listen(serverfd, 100)), "Failed to listen on socket with error=%d errno=%d (%s)",err,errno,strerror(errno));
    debug("[Write] Listen ok");

    while (true) {
        int connfd = 0;
        struct sockaddr_in client = {};
        ssize_t len = 0;
        ssize_t curlen = 0;
        char buf[0x100];
        cretassure((connfd = accept(serverfd, (struct sockaddr*)&client, (socklen_t*)&len))>0, "Failed to accept client");
        info("Write: Accepted client connection!");
        len = 0;
        while (len < sizeof(buf) && (curlen = read(connfd, &buf[len], 1)) == 1){
            if (buf[len] == '\n') break;
            len += curlen;
        }
        {
            buf[len] = 0;
            printf("Write file: '%s'\n",buf);
            int fd = open(buf, O_CREAT | O_TRUNC | O_WRONLY, 0777);
            if (fd != -1){
                while ((len = read(connfd, buf, sizeof(buf)-1)) > 0) {
                    if (write(fd, buf, len) != len) break;
                }
                close(fd); fd = -1;
            }
        }
        info("Write: Client disconnected");
        safeClose(connfd);
    }

error:
    if (err) {
        debug("failed to start writeserver with error=%d",err);
    }
    return NULL;
}

void *deleteserver(void *arg){
    int err = 0;
    int serverfd = 0;
    struct sockaddr_in servaddr = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = htonl(INADDR_ANY),
        .sin_port = htons(5558)
    };

    cretassure((serverfd = socket(AF_INET, SOCK_STREAM, 0))>0, "Failed to creat server socket");
    debug("[Delete] Socket ok");

    cretassure(!(err = bind(serverfd, (struct sockaddr*)&servaddr, sizeof(servaddr))), "Failed to bind socket with error=%d errno=%d (%s)",err,errno,strerror(errno));
    debug("[Delete] Bind ok");

    cretassure(!(err = listen(serverfd, 100)), "Failed to listen on socket with error=%d errno=%d (%s)",err,errno,strerror(errno));
    debug("[Delete] Listen ok");

    while (true) {
        int connfd = 0;
        struct sockaddr_in client = {};
        ssize_t len = 0;
        ssize_t curlen = 0;
        char buf[0x100];
        cretassure((connfd = accept(serverfd, (struct sockaddr*)&client, (socklen_t*)&len))>0, "Failed to accept client");
        info("Delete: Accepted client connection!");
        len = 0;
        while (len < sizeof(buf) && (curlen = read(connfd, &buf[len], 1)) == 1){
            if (buf[len] == '\n') break;
            len += curlen;
        }
        {
            buf[len] = 0;
            printf("Delete path: '%s'\n",buf);
            remove_recursive(buf);
        }
        write(connfd, buf, 1);
        info("Delete: Client disconnected");
        safeClose(connfd);
    }

error:
    if (err) {
        debug("failed to start deleteserver with error=%d",err);
    }
    return NULL;
}

void *controlserver(void *arg){
    int err = 0;
    int serverfd = 0;
    struct sockaddr_in servaddr = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = htonl(INADDR_ANY),
        .sin_port = htons(5666)
    };

    cretassure((serverfd = socket(AF_INET, SOCK_STREAM, 0))>0, "Failed to creat server socket");
    debug("[Control] Socket ok");

    cretassure(!(err = bind(serverfd, (struct sockaddr*)&servaddr, sizeof(servaddr))), "Failed to bind socket with error=%d errno=%d (%s)",err,errno,strerror(errno));
    debug("[Control] Bind ok");

    cretassure(!(err = listen(serverfd, 100)), "Failed to listen on socket with error=%d errno=%d (%s)",err,errno,strerror(errno));
    debug("[Control] Listen ok");

    while (true) {
        int connfd = 0;
        struct sockaddr_in client = {};
        ssize_t len = 0;
        ssize_t curlen = 0;
        char buf[0x100];
        cretassure((connfd = accept(serverfd, (struct sockaddr*)&client, (socklen_t*)&len))>0, "Failed to accept client");
        info("Control: Accepted client connection!");
        len = 0;
        info("Control: Client disconnected");
        safeClose(connfd);
        reboot(0);
    }

error:
    if (err) {
        debug("failed to start controlserver with error=%d",err);
    }
    return NULL;
}

int main(int argc, const char * argv[]) {
    info("Hello from rrjb");
    int ret = 0;

    {//start echo server
        pthread_t t = NULL;
        if (!(ret = pthread_create(&t, NULL, echoserver, NULL))) {
            info("Started echoserver");
        }else{
            error("Failed to start echoserver");
        }
    }
    
    {//start exec server
        pthread_t t = NULL;
        if (!(ret = pthread_create(&t, NULL, execserver, NULL))) {
            info("Started execserver");
        }else{
            error("Failed to start execserver");
        }
    }

    {//start read server
        pthread_t t = NULL;
        if (!(ret = pthread_create(&t, NULL, readserver, NULL))) {
            info("Started readserver");
        }else{
            error("Failed to start readserver");
        }
    }
    
    {//start write server
        pthread_t t = NULL;
        if (!(ret = pthread_create(&t, NULL, writeserver, NULL))) {
            info("Started writeserver");
        }else{
            error("Failed to start writeserver");
        }
    }

    {//start delete server
        pthread_t t = NULL;
        if (!(ret = pthread_create(&t, NULL, deleteserver, NULL))) {
            info("Started deleteserver");
        }else{
            error("Failed to start deleteserver");
        }
    }

    controlserver(NULL);
    
    info("Done rrjb");
    return 0;
}
