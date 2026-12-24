/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later

    An X11 session manager (XSMP) for the window tests: it asks its client to log out, the
    way a desktop does, and says what the client answered.

      gcc -o sm fake-session-manager.c -lSM -lICE
      ./sm OUTPUT          first line: the value for SESSION_MANAGER; SIGUSR1: log out

    Lines: registered, interact, cancel | saved, died | cancelled.
*/

#include <X11/SM/SMlib.h>


#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static FILE *out;
static SmsConn client;
static volatile sig_atomic_t logOut;
static int shuttingDown;

static void say(const char *text)
{
    fprintf(out, "%s\n", text);
    fflush(out);
}

static Status registerClient(SmsConn conn, SmPointer data, char *previous)
{
    (void)data;
    if (previous) {
        free(previous);
        return 0; /* unknown: the client registers again as a new one */
    }
    char *id = SmsGenerateClientID(conn);
    SmsRegisterClientReply(conn, id ? id : strdup("panero-test"));
    client = conn;
    /* as the protocol asks: a first SaveYourself for a new client */
    SmsSaveYourself(conn, SmSaveLocal, False, SmInteractStyleNone, False);
    say("registered");
    return 1;
}

static void interactRequest(SmsConn conn, SmPointer data, int type)
{
    (void)data;
    (void)type;
    say("interact");
    SmsInteract(conn);
}

static void interactDone(SmsConn conn, SmPointer data, Bool cancel)
{
    (void)data;
    if (!cancel)
        return;
    say("cancel");
    shuttingDown = 0;
    SmsShutdownCancelled(conn);
}

static void saveYourselfRequest(SmsConn conn, SmPointer data, int type, Bool shutdown, int style, Bool fast, Bool global)
{
    (void)data;
    (void)global;
    SmsSaveYourself(conn, type, shutdown, style, fast);
}

static void phase2(SmsConn conn, SmPointer data)
{
    (void)data;
    SmsSaveYourselfPhase2(conn);
}

static void saveYourselfDone(SmsConn conn, SmPointer data, Bool success)
{
    (void)data;
    (void)success;
    if (!shuttingDown) {
        SmsSaveComplete(conn);
        return;
    }
    say("saved");
    SmsDie(conn);
    say("died");
}

static void closeConnection(SmsConn conn, SmPointer data, int count, char **reasons)
{
    (void)data;
    IceConn ice = SmsGetIceConnection(conn);
    SmFreeReasons(count, reasons);
    SmsCleanUp(conn);
    IceSetShutdownNegotiation(ice, False);
    IceCloseConnection(ice);
    client = NULL;
}

static void setProperties(SmsConn conn, SmPointer data, int count, SmProp **props)
{
    (void)conn;
    (void)data;
    for (int i = 0; i < count; ++i)
        SmFreeProperty(props[i]);
    free(props);
}

static void deleteProperties(SmsConn conn, SmPointer data, int count, char **names)
{
    (void)conn;
    (void)data;
    for (int i = 0; i < count; ++i)
        free(names[i]);
    free(names);
}

static void getProperties(SmsConn conn, SmPointer data)
{
    (void)data;
    SmsReturnProperties(conn, 0, NULL);
}

static Status newClient(SmsConn conn, SmPointer data, unsigned long *mask, SmsCallbacks *calls, char **reason)
{
    (void)conn;
    (void)data;
    (void)reason;
    *mask = SmsRegisterClientProcMask | SmsInteractRequestProcMask | SmsInteractDoneProcMask | SmsSaveYourselfRequestProcMask
        | SmsSaveYourselfP2RequestProcMask | SmsSaveYourselfDoneProcMask | SmsCloseConnectionProcMask | SmsSetPropertiesProcMask
        | SmsDeletePropertiesProcMask | SmsGetPropertiesProcMask;
    memset(calls, 0, sizeof *calls);
    calls->register_client.callback = registerClient;
    calls->interact_request.callback = interactRequest;
    calls->interact_done.callback = interactDone;
    calls->save_yourself_request.callback = saveYourselfRequest;
    calls->save_yourself_phase2_request.callback = phase2;
    calls->save_yourself_done.callback = saveYourselfDone;
    calls->close_connection.callback = closeConnection;
    calls->set_properties.callback = setProperties;
    calls->delete_properties.callback = deleteProperties;
    calls->get_properties.callback = getProperties;
    return 1;
}

static Bool anyHost(char *host)
{
    (void)host;
    return True; /* only this user reaches the socket's test home */
}

static void ioError(IceConn conn)
{
    (void)conn; /* the client ended without closing: poll() notices */
}

static void asked(int number)
{
    (void)number;
    logOut = 1;
}

int main(int argc, char **argv)
{
    char error[256];
    int count = 0;
    IceListenObj *listeners;
    IceConn connections[16];
    int open = 0;

    out = argc > 1 ? fopen(argv[1], "w") : stdout;
    if (!out)
        return 1;
    signal(SIGUSR1, asked);
    signal(SIGPIPE, SIG_IGN);
    IceSetIOErrorHandler(ioError);
    if (!SmsInitialize("PaneroTest", "1", newClient, NULL, anyHost, sizeof error, error)
        || !IceListenForConnections(&count, &listeners, sizeof error, error)) {
        fprintf(stderr, "%s\n", error);
        return 1;
    }
    for (int i = 0; i < count; ++i)
        IceSetHostBasedAuthProc(listeners[i], anyHost);
    say(IceComposeNetworkIdList(count, listeners));

    for (;;) {
        struct pollfd fds[32];
        int n = 0;
        for (int i = 0; i < count && n < 16; ++i)
            fds[n++] = (struct pollfd){IceGetListenConnectionNumber(listeners[i]), POLLIN, 0};
        const int listening = n;
        for (int i = 0; i < open; ++i)
            fds[n++] = (struct pollfd){IceConnectionNumber(connections[i]), POLLIN, 0};
        poll(fds, n, 200);
        if (logOut && client) {
            logOut = 0;
            shuttingDown = 1;
            SmsSaveYourself(client, SmSaveBoth, True, SmInteractStyleAny, False);
            IceFlush(SmsGetIceConnection(client));
        }
        for (int i = 0; i < listening; ++i) {
            IceAcceptStatus status;
            if (!(fds[i].revents & POLLIN) || open >= 16)
                continue;
            IceConn conn = IceAcceptConnection(listeners[i], &status);
            if (!conn)
                continue;
            while (IceConnectionStatus(conn) == IceConnectPending)
                IceProcessMessages(conn, NULL, NULL);
            if (IceConnectionStatus(conn) == IceConnectAccepted)
                connections[open++] = conn;
            else
                IceCloseConnection(conn);
        }
        for (int i = 0; i < n - listening; ++i) {
            if (!fds[listening + i].revents)
                continue;
            if (IceProcessMessages(connections[i], NULL, NULL) != IceProcessMessagesSuccess) {
                client = NULL;
                memmove(connections + i, connections + i + 1, (open - i - 1) * sizeof *connections);
                --open;
                break;
            }
        }
    }
}
