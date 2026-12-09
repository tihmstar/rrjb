//
//  RRJB.hpp
//  rrjb_client
//
//  Created by tihmstar on 11.11.26.
//

#ifndef RRJB_hpp
#define RRJB_hpp

#include "IDevice.hpp"

#include <libgeneral/Mem.hpp>

#include <vector>

class RRJB {
    IDevice _dev;

public:
    RRJB(IDevice dev);
    ~RRJB();

    void reboot();
    std::string runCommand(const char *cmd);
    tihmstar::Mem getFile(const char *path);
    void deleteFile(const char *path);
    void putFile(const char *path, const void *data, size_t size);

    bool isRamdiskRW();
    bool isFSAPFS();
    bool isRootFSMounted();
    bool isDataFSMounted();


#pragma mark easy funcs
    void remountRamdisk(); //make ramdisk writeable
    void mountRootFS();
    void mountDataFS();
    void fstabRootRW();
};

#endif /* RRJB_hpp */
