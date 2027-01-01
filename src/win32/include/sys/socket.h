// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include "../../neo98_win32.h"
#ifdef __cplusplus
extern "C" {
#endif
int neo98_socket(int domain, int type, int protocol);
int neo98_bind(int fd, const struct sockaddr *address, int length);
int neo98_listen(int fd, int backlog);
int neo98_accept(int fd, struct sockaddr *address, int *length);
int neo98_connect(int fd, const struct sockaddr *address, int length);
long long neo98_send(int fd, const void *buffer, size_t size, int flags);
long long neo98_recv(int fd, void *buffer, size_t size, int flags);
long long neo98_sendto(int fd, const void *buffer, size_t size, int flags, const struct sockaddr *address, int length);
long long neo98_recvfrom(int fd, void *buffer, size_t size, int flags, struct sockaddr *address, int *length);
int neo98_shutdown(int fd, int how);
int neo98_setsockopt(int fd, int level, int name, const void *value, int length);
int neo98_getsockopt(int fd, int level, int name, void *value, int *length);
int neo98_getsockname(int fd, struct sockaddr *address, int *length);
int neo98_getpeername(int fd, struct sockaddr *address, int *length);
#ifdef __cplusplus
}
#endif
#define socket neo98_socket
#define bind neo98_bind
#define listen neo98_listen
#define accept neo98_accept
#define connect neo98_connect
#define send neo98_send
#define recv neo98_recv
#define sendto neo98_sendto
#define recvfrom neo98_recvfrom
#define shutdown neo98_shutdown
#define setsockopt neo98_setsockopt
#define getsockopt neo98_getsockopt
#define getsockname neo98_getsockname
#define getpeername neo98_getpeername
#ifndef SHUT_RD
#define SHUT_RD SD_RECEIVE
#define SHUT_WR SD_SEND
#define SHUT_RDWR SD_BOTH
#endif
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
#ifndef SOCK_CLOEXEC
#define SOCK_CLOEXEC 0
#endif
