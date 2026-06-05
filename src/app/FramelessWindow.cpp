#include "app/FramelessWindow.h"
#include "app/TitleBar.h"

#include <QVBoxLayout>
#include <QEvent>
#include <QShowEvent>

#ifdef _WIN32
#  include <windows.h>
#  include <windowsx.h>
#  include <dwmapi.h>
#endif

FramelessWindow::FramelessWindow(QWidget* parent)
    : QWidget(parent)
{
    setObjectName("FramelessRoot");
    setMinimumSize(900, 600);

    m_root = new QVBoxLayout(this);
    m_root->setContentsMargins(0, 0, 0, 0);
    m_root->setSpacing(0);

    m_titleBar = new TitleBar(this);
    m_root->addWidget(m_titleBar);

    m_content = new QWidget(this);   // replaced by setContentWidget()
    m_root->addWidget(m_content, 1);
}

void FramelessWindow::setContentWidget(QWidget* content)
{
    if (!content || content == m_content)
        return;
    m_root->replaceWidget(m_content, content);
    m_content->deleteLater();
    m_content = content;
}

void FramelessWindow::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
#ifdef _WIN32
    if (!m_shadowApplied) {
        m_shadowApplied = true;
        const HWND hwnd = reinterpret_cast<HWND>(winId());
        // Re-apply frame so our WM_NCCALCSIZE handler takes effect.
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
        // Let DWM render a native drop shadow into a 1px margin.
        const MARGINS shadow{1, 1, 1, 1};
        DwmExtendFrameIntoClientArea(hwnd, &shadow);
    }
#endif
}

void FramelessWindow::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange && m_titleBar)
        m_titleBar->setMaximized(isMaximized());
}

bool FramelessWindow::nativeEvent(const QByteArray& eventType, void* message, qintptr* result)
{
#ifdef _WIN32
    Q_UNUSED(eventType);
    MSG* msg = static_cast<MSG*>(message);
    const HWND hwnd = msg->hwnd;

    switch (msg->message) {
    case WM_NCCALCSIZE: {
        // Returning 0 with wParam == TRUE makes the whole window the client
        // area (no native frame drawn) while WS_THICKFRAME keeps it resizable.
        if (msg->wParam == TRUE) {
            *result = 0;
            return true;
        }
        break;
    }
    case WM_NCHITTEST: {
        const qreal dpr = devicePixelRatioF();
        const LONG gx = GET_X_LPARAM(msg->lParam);
        const LONG gy = GET_Y_LPARAM(msg->lParam);

        RECT rc;
        GetWindowRect(hwnd, &rc);
        const LONG px = gx - rc.left;          // physical px within window
        const LONG py = gy - rc.top;
        const LONG w  = rc.right - rc.left;
        const LONG h  = rc.bottom - rc.top;
        const LONG bw = static_cast<LONG>(m_borderWidth * dpr);

        const bool maximized = IsZoomed(hwnd);
        if (!maximized) {
            const bool left   = px < bw;
            const bool right  = px >= w - bw;
            const bool top    = py < bw;
            const bool bottom = py >= h - bw;

            if (top && left)     { *result = HTTOPLEFT;     return true; }
            if (top && right)    { *result = HTTOPRIGHT;    return true; }
            if (bottom && left)  { *result = HTBOTTOMLEFT;  return true; }
            if (bottom && right) { *result = HTBOTTOMRIGHT; return true; }
            if (left)            { *result = HTLEFT;        return true; }
            if (right)           { *result = HTRIGHT;       return true; }
            if (top)             { *result = HTTOP;         return true; }
            if (bottom)          { *result = HTBOTTOM;      return true; }
        }

        // Title bar area: caption (native drag/snap/double-click) unless the
        // cursor is over an interactive control (the window buttons).
        const LONG titleH = static_cast<LONG>(m_titleBar->height() * dpr);
        if (py >= 0 && py < titleH) {
            const QPoint local(static_cast<int>(px / dpr),
                               static_cast<int>(py / dpr));
            if (m_titleBar->isInteractiveAt(local)) {
                *result = HTCLIENT;
                return true;
            }
            *result = HTCAPTION;
            return true;
        }

        *result = HTCLIENT;
        return true;
    }
    case WM_GETMINMAXINFO: {
        // Clamp "maximized" to the monitor work area so the taskbar stays visible.
        MINMAXINFO* mmi = reinterpret_cast<MINMAXINFO*>(msg->lParam);
        HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(mon, &mi)) {
            const RECT work = mi.rcWork;
            const RECT full = mi.rcMonitor;
            mmi->ptMaxPosition.x = work.left - full.left;
            mmi->ptMaxPosition.y = work.top - full.top;
            mmi->ptMaxSize.x = work.right - work.left;
            mmi->ptMaxSize.y = work.bottom - work.top;
        }
        const qreal dpr = devicePixelRatioF();
        mmi->ptMinTrackSize.x = static_cast<LONG>(minimumWidth() * dpr);
        mmi->ptMinTrackSize.y = static_cast<LONG>(minimumHeight() * dpr);
        *result = 0;
        return true;
    }
    default:
        break;
    }
#endif
    return QWidget::nativeEvent(eventType, message, result);
}
