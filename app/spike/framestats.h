// SPDX-License-Identifier: MIT
#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>
#include <atomic>

class QQuickWindow;

// Measures how often the scene graph actually presents a frame.
//
// Qt Quick renders on demand: with nothing changing, no frames are drawn.
// FrameStats counts frames in the render thread (QQuickWindow::frameSwapped)
// and prints one line per second while frames happen, plus how long the app
// stayed idle in between. The output goes to stdout, i.e. the journal.
class FrameStats : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // Tab auto-cycle period for unattended measurements (SPIKE_AUTOCYCLE_MS).
    Q_PROPERTY(int autoCycleMs READ autoCycleMs CONSTANT)

public:
    explicit FrameStats(QObject *parent = nullptr);

    int autoCycleMs() const { return m_autoCycleMs; }

    // Called from QML once the window exists.
    Q_INVOKABLE void watch(QObject *window);

private:
    void onFrameSwapped(); // render thread
    void report();         // GUI thread, once per second

    int m_autoCycleMs = 0;
    QTimer m_reportTimer;
    QElapsedTimer m_frameClock; // used only in the render thread
    std::atomic<int> m_frames{0};
    std::atomic<qint64> m_maxFrameGapUs{0};
    int m_idleSeconds = 0;
};
