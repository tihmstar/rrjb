//
//  IDevice.hpp
//  rrjb_client
//
//  Created by tihmstar on 11.11.26.
//

#ifndef IDevice_hpp
#define IDevice_hpp

#include <functional>
#include <iostream>

#include <stdlib.h>

class IDevice {
    std::string _udid;
public:
    IDevice();
    ~IDevice();

    std::string getUDID();

    int openPort(uint16_t port);

    
#pragma mark static functions
    static void register_DeviceDiscovery(std::function<void(IDevice dev)> handler);
    static void unregister_DeviceDiscovery(void) noexcept;
    
    static IDevice getDevice(const char *udid);
    static int closeDevicePort(int fd);
    static void setFDBlocking(int fd, bool blocking);
    static ssize_t deviceSend(int fd, const void *buf, size_t size);
    static ssize_t deviceReceive(int fd, void *buf, size_t size);
};

#endif /* IDevice_hpp */
