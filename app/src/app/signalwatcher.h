// SPDX-License-Identifier: MIT
#pragma once

#include <QObject>
#include <initializer_list>

class QSocketNotifier;

// Delivers Unix signals (SIGTERM, ...) as a Qt signal on the event loop.
//
// A signal handler may only call async-signal-safe functions, so it cannot
// touch Qt. It writes the signal number to one end of a socket pair (the
// "self-pipe trick"), and a QSocketNotifier on the other end wakes the event
// loop, which emits received() in normal, safe code.
class SignalWatcher : public QObject
{
    Q_OBJECT

public:
    explicit SignalWatcher(std::initializer_list<int> signalNumbers, QObject *parent = nullptr);

signals:
    void received(int signalNumber);

private:
    static void handler(int signalNumber);
    static int s_fds[2];
    QSocketNotifier *m_notifier = nullptr;
};
