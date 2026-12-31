// SPDX-License-Identifier: MIT
#include "powerbutton.h"

#include <QFile>
#include <QSocketNotifier>
#include <QtGlobal>

#include <cerrno>
#include <fcntl.h>
#include <linux/input.h>
#include <unistd.h>

PowerButton::PowerButton(QObject *parent) : QObject(parent)
{
    const QString path = qEnvironmentVariable(
        "ESPRESSO_POWER_KEY", QStringLiteral("/dev/input/by-path/platform-gpio-keys-event"));
    m_fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (m_fd < 0)
        return; // a PC
    m_hold.setSingleShot(true);
    m_hold.setInterval(kLongPressMs);
    connect(&m_hold, &QTimer::timeout, this, &PowerButton::longPressed);
    m_notifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, &PowerButton::readEvents);
}

PowerButton::~PowerButton()
{
    if (m_fd < 0)
        return;
    delete m_notifier; // before the descriptor it watches
    ::close(m_fd);
}

void PowerButton::readEvents()
{
    input_event event;
    ssize_t size;
    while ((size = ::read(m_fd, &event, sizeof event)) == ssize_t(sizeof event)) {
        if (event.type != EV_KEY || event.code != KEY_POWER)
            continue; // the volume keys
        if (event.value == 1) {
            m_hold.start();
        } else if (event.value == 0 && m_hold.isActive()) {
            m_hold.stop();
            emit shortPressed();
        } // 2 is autorepeat; a release after the long press says nothing new
    }
    // The device is gone: an always-readable descriptor would spin the CPU.
    if (size == 0 || (size < 0 && errno != EAGAIN && errno != EINTR))
        m_notifier->setEnabled(false);
}
