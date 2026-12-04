//
// Created by matadoryuki on 13/06/2024.
//

#ifndef INJECTOR_LITE_FREEFIRE_BASE_CONST_H
#define INJECTOR_LITE_FREEFIRE_BASE_CONST_H


#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <string>
#include <vector>
#include <errno.h>
#include <stdio.h>
#include <sys/un.h>

// The app <-> daemon channel is a pair of FIFOs in the app private directory,
// see Socket/Handshake.h and Socket/Chan.h. There is no unix socket in this
// build, so nothing shows up in /proc/net/unix.

// Upper bound accepted by receive(); anything above is treated as hostile.
#define MAX_FRAME_SIZE (64 * 1024)



#endif //INJECTOR_LITE_FREEFIRE_BASE_CONST_H
