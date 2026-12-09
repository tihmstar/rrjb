//
//  RRJB.cpp
//  rrjb_client
//
//  Created by tihmstar on 11.11.26.
//
#include <libgeneral/macros.h>

#include "RRJB.hpp"

#include <fcntl.h>
#include <unistd.h>
#include <sys/socket.h>

#define EXEC_PORT 5555
#define READFILE_PORT 5556
#define WRITEFILE_PORT 5557
#define DELETEFILE_PORT 5558
#define REBOOT_PORT 5666

#pragma mark helper
void replaceAll(std::string& str, const std::string& from, const std::string& to) {
    if(from.empty())
        return;
    size_t start_pos = 0;
    while((start_pos = str.find(from, start_pos)) != std::string::npos) {
        str.replace(start_pos, from.length(), to);
        start_pos += to.length();
    }
}

#pragma mark RRJB
RRJB::RRJB(IDevice dev)
: _dev(dev)
{
    //
}

RRJB::~RRJB(){
    //
}

void RRJB::reboot(){
    int fd = -1;
    cleanup([&]{
        safeCloseCustom(fd, IDevice::closeDevicePort);
    });
    retassure((fd = _dev.openPort(REBOOT_PORT)) != -1, "Failed to open reboot port");
}

std::string RRJB::runCommand(const char *cmd){
    int fd = -1;
    cleanup([&]{
        safeCloseCustom(fd, IDevice::closeDevicePort);
    });
    ssize_t didReceive = 0;
    ssize_t totalReceived = 0;
    retassure((fd = _dev.openPort(EXEC_PORT)) != -1, "Failed to open exec port");
    IDevice::deviceSend(fd, cmd, strlen(cmd));
    
    IDevice::setFDBlocking(fd, false);
    std::string ret;

    uint8_t buf[0x1000] = {};
    debug("CMD '%s' :\n",cmd);
    do {
        didReceive = IDevice::deviceReceive(fd, buf, sizeof(buf));
        if (didReceive < 0){
            if (totalReceived == 0){
                debug("Failed to receive response");
            }
            break;
        }
        totalReceived += didReceive;
        std::string cur{(char*)buf,(char*)buf+didReceive};
#ifdef DEBUG
        printf("%s",cur.c_str());
#endif
        ret += cur;
    } while (didReceive);
    return ret;
}

tihmstar::Mem RRJB::getFile(const char *path){
    int fd = -1;
    cleanup([&]{
        safeCloseCustom(fd, IDevice::closeDevicePort);
    });
    ssize_t didReceive = 0;
    retassure((fd = _dev.openPort(READFILE_PORT)) != -1, "Failed to open read port");
    IDevice::deviceSend(fd, path, strlen(path));
    IDevice::deviceSend(fd, "\n", 1);

    IDevice::setFDBlocking(fd, false);

    tihmstar::Mem ret;
    uint8_t buf[0x1000] = {};
    do {
        didReceive = IDevice::deviceReceive(fd, buf, sizeof(buf));
        retassure(didReceive >= 0, "Failed to receive response");
        ret.append(buf, didReceive);
    } while (didReceive == sizeof(buf));
    return ret;
}

void RRJB::deleteFile(const char *path){
    int fd = -1;
    cleanup([&]{
        safeCloseCustom(fd, IDevice::closeDevicePort);
    });
    retassure((fd = _dev.openPort(DELETEFILE_PORT)) != -1, "Failed to open delete port");
    IDevice::deviceSend(fd, path, strlen(path));
    IDevice::deviceSend(fd, "\n", 1);
    uint8_t byte;
    assure(IDevice::deviceReceive(fd, &byte, 1) == 1);
}

void RRJB::putFile(const char *path, const void *data, size_t size){
    int fd = -1;
    cleanup([&]{
        safeCloseCustom(fd, IDevice::closeDevicePort);
    });
    try {
        deleteFile(path);
    } catch (tihmstar::exception &e) {
        debug("Failed to delete file '%s' with err:\n",path,e.dumpStr().c_str());
    }
    retassure((fd = _dev.openPort(WRITEFILE_PORT)) != -1, "Failed to open write port");
    IDevice::deviceSend(fd, path, strlen(path));
    assure(IDevice::deviceSend(fd, "\n", 1) == 1);

    const uint8_t *ptr = (const uint8_t *)data;
    while (size) {
        ssize_t didSent = 0;
        size_t curSize = size;
        if (curSize > 0x1000) curSize = 0x1000;
        retassure((didSent = IDevice::deviceSend(fd, ptr, curSize)) == curSize, "Failed to send file");
        size -= curSize;
        ptr += curSize;
    }
}

bool RRJB::isRamdiskRW(){
    std::string output = runCommand("/sbin/mount");
    ssize_t nextnl = output.find("\n");
    assure(nextnl != std::string::npos);
    std::string firstline = output.substr(0,nextnl);
    return firstline.find("read-only") == std::string::npos;
}

bool RRJB::isFSAPFS(){
    std::string output = runCommand("/sbin/mount");
    return output.find("apfs") != std::string::npos;
}

bool RRJB::isRootFSMounted(){
    std::string output = runCommand("/sbin/mount");
    while (1) {
        ssize_t nextnl = output.find("\n");
        if (nextnl == std::string::npos) return false;
        std::string firstline = output.substr(0,nextnl);
        output = output.substr(nextnl+1);
        if (firstline.find("/dev/disk0s1s1") != std::string::npos) return true;
    }
}

bool RRJB::isDataFSMounted(){
    std::string output = runCommand("/sbin/mount");
    while (1) {
        ssize_t nextnl = output.find("\n");
        if (nextnl == std::string::npos) return false;
        std::string firstline = output.substr(0,nextnl);
        output = output.substr(nextnl+1);
        if (firstline.find("/dev/disk0s1s2") != std::string::npos) return true;
    }
}

#pragma mark easy funcs
void RRJB::remountRamdisk(){
    if (isRamdiskRW()) return;
    runCommand("/sbin/mount -t hfs /dev/md0 /");
    retassure(isRamdiskRW(), "Failed to remount ramdisk RW");
}

void RRJB::mountRootFS(){
    if (isRootFSMounted()) return;
    if (isFSAPFS()){
        runCommand("/sbin/mount -t apfs /dev/disk0s1s1 /mnt1");
    }else{
        runCommand("/sbin/mount -t hfs /dev/disk0s1s1 /mnt1");
    }
    retassure(isRootFSMounted(), "Failed to mount Rootfs");
}

void RRJB::mountDataFS(){
    if (isDataFSMounted()) return;
    if (isFSAPFS()){
        runCommand("/sbin/mount -t apfs /dev/disk0s1s2 /mnt2");
    }else{
        runCommand("/sbin/mount -t hfs /dev/disk0s1s2 /mnt2");
    }
    retassure(isRootFSMounted(), "Failed to mount Datafs");
}

void RRJB::fstabRootRW(){
    retassure(isRootFSMounted(), "Rootfs not mounted");
    auto fstab = getFile("/mnt1/etc/fstab");
    std::string fstabstr{(char*)fstab.data(),fstab.size()};
    info("Old fstab:\n%s",fstabstr.c_str());
    replaceAll(fstabstr, " ro", " rw");
    replaceAll(fstabstr, "\tro", "\trw");
    info("New fstab:\n%s",fstabstr.c_str());
    putFile("/mnt1/etc/fstab", fstabstr.data(), fstabstr.size());
}
