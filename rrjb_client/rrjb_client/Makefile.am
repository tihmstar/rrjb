AM_CFLAGS = $(GLOBAL_CFLAGS) $(libgeneral_CFLAGS) $(libusbmuxd_CFLAGS)
AM_CXXFLAGS = $(AM_CFLAGS) $(GLOBAL_CXXFLAGS)
AM_LDFLAGS = $(libgeneral_LIBS) $(libusbmuxd_LIBS)

bin_PROGRAMS = rrjb_client

rrjb_client_CFLAGS = $(AM_CFLAGS)
rrjb_client_CXXFLAGS = $(AM_CXXFLAGS)
rrjb_client_LDFLAGS = $(AM_LDFLAGS)
rrjb_client_SOURCES = 	main.cpp \
                        IDevice.cpp \
                        RRJB.cpp
