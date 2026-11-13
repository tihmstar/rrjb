//
//  IDevice.cpp
//  rrjb_client
//
//  Created by tihmstar on 11.11.26.
//
#include <libgeneral/macros.h>

#include "IDevice.hpp"

#include <usbmuxd.h>
#include <unistd.h>
#include <fcntl.h>

#define DEVICE_ECHO_PORT 4444

#pragma mark static vars
static std::mutex gDeviceDiscoveryHandlerLck;
static std::function<void(IDevice &dev)> gDeviceDiscoveryHandler = nullptr;
static usbmuxd_subscription_context_t gUsbmuxdContext = NULL;

#pragma mark callbacks
void usbmuxd_event_callback(const usbmuxd_event_t *event, void *user_data) noexcept{
    std::unique_lock<std::mutex> ul(gDeviceDiscoveryHandlerLck);
    if (!gDeviceDiscoveryHandler){
        debug("Received usbmuxd_event_callback event type=%d, but no handler is registered",event->event);
    }
    if (event->event == UE_DEVICE_ADD) {
        if (event->device.conn_type != CONNECTION_TYPE_USB) return;
        info("[iDevice attached] %s",event->device.udid);
        try {
            IDevice dev;
            dev = IDevice::getDevice(event->device.udid);
            gDeviceDiscoveryHandler(dev);
        } catch (tihmstar::exception &e) {
            debug("%s",e.dumpStr().c_str());
        } catch (...){
            error("caught unknown exception in usbmuxd_event_callback");
        }
    }
}

#pragma mark IDevice
IDevice::IDevice(){
    //
}

IDevice::~IDevice(){
    //
}

std::string IDevice::getUDID(){
    return _udid;
}

int IDevice::openPort(uint16_t port){
    int err = 0;
    int retfd = -1;
    usbmuxd_device_info_t udev = {};
    auto udid = getUDID();
    retassure((err = usbmuxd_get_device(udid.c_str(), &udev, DEVICE_LOOKUP_USBMUX)) > 0,"Failed to usbmuxd open device '%s'",udid.c_str());
    retassure((retfd = usbmuxd_connect(udev.handle, port)) > 0, "Failed to connect to port %u on device '%s' with errno=%d (%s)",port,udid.c_str(),-retfd,strerror(-retfd));

    {
        //default socket is blocking
#ifdef F_GETFL
        int flags = fcntl(retfd, F_GETFL, 0);
        fcntl(retfd, F_SETFL, flags & ~O_NONBLOCK);
#endif
    }
    
    return retfd;
}


#pragma mark static
void IDevice::register_DeviceDiscovery(std::function<void(IDevice dev)> handler){
    std::unique_lock<std::mutex> ul(gDeviceDiscoveryHandlerLck);
    gDeviceDiscoveryHandler = handler;
    retassure(!usbmuxd_events_subscribe(&gUsbmuxdContext,usbmuxd_event_callback, NULL), "Failed to subscribe to usbmuxd events");
}

void IDevice::unregister_DeviceDiscovery(void) noexcept{
    std::unique_lock<std::mutex> ul(gDeviceDiscoveryHandlerLck);
    usbmuxd_events_unsubscribe(gUsbmuxdContext); gUsbmuxdContext = NULL;
    gDeviceDiscoveryHandler = nullptr;
}

IDevice IDevice::getDevice(const char *udid){
    bool didGetInfo = false;
    IDevice dev;

    auto getinfo = [&]{
        int fd = -1;
        cleanup([&]{
            safeClose(fd);
        });
        int err = 0;
        usbmuxd_device_info_t udev = {};
        retassure((err = usbmuxd_get_device(udid, &udev, DEVICE_LOOKUP_USBMUX)) > 0,"Failed to usbmuxd open device '%s'",udid);
        retassure((fd = usbmuxd_connect(udev.handle, DEVICE_ECHO_PORT)) > 0, "Failed to connect to port %u on device '%s'",DEVICE_ECHO_PORT,udid);
        dev._udid = udev.udid;

        char buf1[] = "Hello tihmstar";
        char buf2[] = "Hello tihmstar";
        uint32_t send_bytes = 0;
        if (usbmuxd_send(fd, "Hello tihmstar", sizeof(buf1), &send_bytes)) return false;
        if (send_bytes != sizeof(buf1)) return false;
        memset(buf2, 0, sizeof(buf2));
        send_bytes = 0;
        if (usbmuxd_recv(fd, buf2, sizeof(buf2), &send_bytes)) return false;
        if (send_bytes != sizeof(buf1)) return false;
        if (memcmp(buf1, buf2, sizeof(buf1))) return false;
        return true;
    };
    try {
        didGetInfo = getinfo();
    } catch (...) {
        //
    }
    for (int i=0; !didGetInfo; i++) {
        if ((i%10) == 0) info("[%3d] Waiting for device...",i);
        sleep(1);
        try {
            didGetInfo = getinfo();
        } catch (...) {
            didGetInfo = false;
        }
    }
    retassure(didGetInfo, "Timeout trying to connect to device");
    return dev;
}

int IDevice::closeDevicePort(int fd){
    return usbmuxd_disconnect(fd);
}

void IDevice::setFDBlocking(int fd, bool blocking){
    if (blocking){
#ifdef F_GETFL
        int flags = fcntl(fd, F_GETFL, 0);
        fcntl(fd, F_SETFL, flags & ~O_NONBLOCK);
#endif
    }else{
#ifdef F_GETFL
        int flags = fcntl(fd, F_GETFL, 0);
        fcntl(fd, F_SETFL, flags | O_NONBLOCK);
#endif
    }
}

ssize_t IDevice::deviceSend(int fd, const void *buf, size_t size){
    uint32_t didSend = 0;
    int retval = 0;
    retval = usbmuxd_send(fd,(const char *)buf, (uint32_t)size, &didSend);
    if (retval < 0) return retval;
    else return (uint32_t)didSend;
}

ssize_t IDevice::deviceReceive(int fd, void *buf, size_t size){
    uint32_t didReceive = 0;
    int retval = 0;
    retval = usbmuxd_recv_timeout(fd,(char *)buf, (uint32_t)size, &didReceive, 100);
    if (retval < 0) return retval;
    else return (uint32_t)didReceive;
}
