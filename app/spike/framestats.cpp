// SPDX-License-Identifier: MIT
#include "framestats.h"

#include <QQuickWindow>
#include <QtGlobal>
#include <cstdio>

FrameStats::FrameStats(QObject *parent) : QObject(parent)
{
    m_autoCycleMs = qEnvironmentVariableIntValue("SPIKE_AUTOCYCLE_MS");
    m_reportTimer.setInterval(1000);
    connect(&m_reportTimer, &QTimer::timeout, this, &FrameStats::report);
}

void FrameStats::watch(QObject *object)
{
    auto *window = qobject_cast<QQuickWindow *>(object);
    if (!window)
        return;
    // frameSwapped is emitted by the render thread. A direct connection runs
    // our slot right there, so we read the time when the frame was presented.
    connect(window, &QQuickWindow::frameSwapped, this, &FrameStats::onFrameSwapped,
            Qt::DirectConnection);
    m_reportTimer.start();
    std::printf("spike: watching %dx%d, autocycle %d ms\n",
                window->width(), window->height(), m_autoCycleMs);
    std::fflush(stdout);
}

void FrameStats::onFrameSwapped()
{
    if (m_frameClock.isValid()) {
        const qint64 gap = m_frameClock.nsecsElapsed() / 1000;
        // Only frames inside a burst (< 0.5 s apart) count toward smoothness.
        if (gap < 500000 && gap > m_maxFrameGapUs.load())
            m_maxFrameGapUs.store(gap);
    }
    m_frameClock.restart();
    m_frames.fetch_add(1);
}

void FrameStats::report()
{
    const int frames = m_frames.exchange(0);
    const qint64 maxGap = m_maxFrameGapUs.exchange(0);
    if (frames == 0) {
        ++m_idleSeconds;
        return;
    }
    if (m_idleSeconds > 0)
        std::printf("spike: idle %d s (0 frames)\n", m_idleSeconds);
    m_idleSeconds = 0;
    std::printf("spike: %d frames/s, worst gap %.1f ms\n", frames, maxGap / 1000.0);
    std::fflush(stdout);
}
