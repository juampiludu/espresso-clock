// SPDX-License-Identifier: MIT
#include "signalwatcher.h"

#include <QSocketNotifier>
#include <QtGlobal>
#include <cerrno>
#include <csignal>
#include <sys/socket.h>
#include <unistd.h>

int SignalWatcher::s_fds[2] = {-1, -1};

SignalWatcher::SignalWatcher(std::initializer_list<int> signalNumbers, QObject *parent)
    : QObject(parent)
{
    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, s_fds) != 0) {
        qWarning("SignalWatcher: socketpair failed (errno %d)", errno);
        return;
    }
    m_notifier = new QSocketNotifier(s_fds[1], QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, [this] {
        int signalNumber = 0;
        if (::read(s_fds[1], &signalNumber, sizeof signalNumber) == sizeof signalNumber)
            emit received(signalNumber);
    });

    struct sigaction action = {};
    action.sa_handler = &SignalWatcher::handler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESTART;
    for (int signalNumber : signalNumbers)
        ::sigaction(signalNumber, &action, nullptr);
}

void SignalWatcher::handler(int signalNumber)
{
    // Only write(): it is async-signal-safe. Preserve errno for the code that
    // was interrupted.
    const int savedErrno = errno;
    [[maybe_unused]] const ssize_t written = ::write(s_fds[0], &signalNumber, sizeof signalNumber);
    errno = savedErrno;
}
