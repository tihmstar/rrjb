//
//  main.cpp
//  rrjb_client
//
//  Created by tihmstar on 09.11.26.
//

#include <libgeneral/macros.h>

#include "IDevice.hpp"
#include "RRJB.hpp"

#include <libgeneral/Event.hpp>
#include <libgeneral/Utils.hpp>

#include <iostream>
#include <vector>
#include <memory>

#include <getopt.h>

static struct option longopts[] = {
    { "help",           no_argument,        NULL, 'h' },
    { "delete",         required_argument,  NULL, 'd' },
    { "put",            required_argument,  NULL, 'p' },
    { "run",            required_argument,  NULL, 'r' },
    { "udid",           required_argument,  NULL, 'u' },
    { "wait",           no_argument,        NULL, 'w' },

    { "fstab-rw",       no_argument,        NULL,  0  },
    { "ramdisk-rw",     no_argument,        NULL,  0  },
    { "reboot",         no_argument,        NULL,  0  },
    { NULL, 0, NULL, 0 }
};

static void cmd_help(){
    info(   "Usage: rrjb [parameters]\n"
            "Jailbreak device from ramdisk\n\n"
            "  -h, --helpt\t\t\tDisplays this helpscreen\n"
            "  -d, --delete <dstpath>\tDelete file at path\n"
            "  -p, --put <srcpath>,<dstpath>\tPut file to device\n"
            "  -r, --run <cmd>\t\tRun command\n"
            "  -u, --udid <UDID>\t\tSelect device by UDID\n"
            "  -w, --wait\t\t\tWait for device\n"
            "      --fstab-rw\t\tmark rootfs as rw in /etc/fstab\n"
            "      --ramdisk-rw\t\tRemount ramdisk to be RW\n"
            "      --reboot\t\t\treboot device\n"
           );
}

MAINFUNCTION
int main_r(int argc, const char * argv[]) {
    info("%s",VERSION_STRING);
    int optindex = 0;
    int opt = 0;
    
    bool waitFlag = false;

    const char *udid = NULL;

    IDevice dev;
    std::shared_ptr<RRJB> rrjb;
    
    auto getdevice = [&](){
        if (waitFlag) {
            tihmstar::Event deviceEvent;
            uint64_t wevent = deviceEvent.getNextEvent();
            IDevice::register_DeviceDiscovery([&dev, &waitFlag, udid, &deviceEvent](IDevice ldev){
                if (waitFlag) {
                    if (!udid || ldev.getUDID() == udid) {
                        dev = ldev;
                        waitFlag = false;
                        deviceEvent.notifyAll();
                    }
                }
            });
            if (udid) {
                info("Waiting for device with UDID '%s' ....",udid);
            }else{
                info("Waiting for device....");
            }
            deviceEvent.waitForEvent(wevent);
            IDevice::unregister_DeviceDiscovery();
        }else{
            try {
                dev = IDevice::getDevice(udid);
            } catch (tihmstar::exception &e) {
                error("Failed to find device");
                return -1;
            }
        }
        return 0;
    };
    auto getrrjb = [&](){
        if (!rrjb){
            retassure(!getdevice(), "Failed to get device");
            rrjb = std::make_shared<RRJB>(dev);
            
            {
                //init
                info("[+] Mounting Rootfs");
                rrjb->mountRootFS();
                info("[*] Rootfs mounted!");

                info("[+] Mounting Datafs");
                rrjb->mountDataFS();
                info("[*] Datafs mounted!");
            }
        }
        return rrjb;
    };
    
    while ((opt = getopt_long(argc, (char* const *)argv, "hd:p:r:u:w", longopts, &optindex)) >= 0) {
        switch (opt) {
            case 'h': // long option: "help"
                cmd_help();
                return 0;
            case 'd': // long option: "delete"
            {
                info("[+] Deleting '%s'",optarg);
                getrrjb()->deleteFile(optarg);
            }
                break;
            case 'p': // long option: "put"
            {
                std::string putssrc = optarg;
                ssize_t comma = putssrc.find(",");
                if (comma == std::string::npos) {
                    info("[+] Creating empty file '%s'",putssrc.c_str());
                    getrrjb()->putFile(putssrc.c_str(), NULL, 0);
                }else{
                    std::string putdst = putssrc.substr(comma+1);
                    putssrc = putssrc.substr(0,comma);
                    auto f = tihmstar::readFile(putssrc.c_str());
                    info("[+] Putting '%s' to '%s'",putssrc.c_str(),putdst.c_str());
                    getrrjb()->putFile(putdst.c_str(), f.data(), f.size());
                }
            }
                break;
            case 'r': // long option: "run"
            {
                info("[+] Running '%s'",optarg);
                getrrjb()->runCommand(optarg);
            }
                break;
            case 'u': // long option: "udid"
                udid = optarg;
                break;
            case 'w': // long option: "wait"
                waitFlag = true;
                break;
            case 0:
            {
                std::string curopt = longopts[optindex].name;
                if (curopt == "fstab-rw") {
                    info("[+] Modifying /etf/fstab to mount / as rw");
                    getrrjb()->fstabRootRW();
                    info("[*] fstab modified!");
                }else if (curopt == "fstab-rw") {
                    info("[+] Remounting ramdisk RW");
                    getrrjb()->remountRamdisk();
                    info("[*] Ramdisk mounted RW!");
                } else if (curopt == "reboot") {
                    info("[+] Rebooting device");
                    getrrjb()->reboot();
                } else{
                    error("Unknown longopt='%s'",curopt.c_str());
                    return -1;
                }
            }
                break;

            default:
                cmd_help();
                return -1;
        }
    }
    if (!rrjb){
        cmd_help();
        return 0;
    }
    
    info("Done");
    return 0;
}
