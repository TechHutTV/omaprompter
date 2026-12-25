#include "drmoutput.h"

#include <QScopeGuard>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <libudev.h>
#include <sys/mman.h>
#include <unistd.h>
#include <xf86drm.h>

namespace {

// Where the udev rule puts the displays that are for the app.
constexpr char seat[] = "seat-prompter";

QString reason(int error) {
    return QString::fromLocal8Bit(strerror(error));
}

} // namespace

DrmOutput::DrmOutput(QObject *parent) : Output(parent), m_udev(udev_new()) {
    // One plugged in display is several events.
    m_settle.setSingleShot(true);
    m_settle.setInterval(100);
    connect(&m_settle, &QTimer::timeout, this, &DrmOutput::refresh);

    // A flip that was never answered, such as after the driver restarted. Taking
    // the display again leaves behind an answer that is only late, which would
    // pass for a later frame's.
    m_late.setSingleShot(true);
    m_late.setInterval(1000);
    connect(&m_late, &QTimer::timeout, this, [this] {
        const QString name = m_display.monitor.name;
        const QImage frame = m_frame;
        QString why;
        if (start(name, &why).isEmpty())
            lose(name, why);
        else
            show(frame);
    });

    m_again.setSingleShot(true);
    m_again.setInterval(2);
    connect(&m_again, &QTimer::timeout, this, &DrmOutput::flip);

    if (!m_udev)
        return;
    // The events udev sends once its rules have been applied, so a display
    // that has just appeared already belongs to the user.
    m_events = udev_monitor_new_from_netlink(m_udev, "udev");
    if (m_events && udev_monitor_filter_add_match_subsystem_devtype(m_events, "drm", nullptr) >= 0
        && udev_monitor_enable_receiving(m_events) >= 0) {
        m_plugged = std::make_unique<QSocketNotifier>(udev_monitor_get_fd(m_events), QSocketNotifier::Read);
        connect(m_plugged.get(), &QSocketNotifier::activated, this, [this] {
            while (udev_device *device = udev_monitor_receive_device(m_events))
                udev_device_unref(device);
            m_settle.start();
        });
    }
    refresh();
}

DrmOutput::~DrmOutput() {
    stop();
    m_plugged.reset();
    if (m_events)
        udev_monitor_unref(m_events);
    if (m_udev)
        udev_unref(m_udev);
}

Monitor DrmOutput::describe(const QByteArray &edid) {
    Monitor monitor;
    if (edid.size() < 128)
        return monitor;
    const auto *bytes = reinterpret_cast<const uchar *>(edid.constData());
    // Three letters of five bits each.
    const int maker = bytes[8] << 8 | bytes[9];
    for (int shift : {10, 5, 0})
        monitor.maker += QChar('A' - 1 + (maker >> shift & 31));
    // Four descriptors, which are texts when they start with zeros.
    for (int at = 54; at < 126; at += 18) {
        if (bytes[at] || bytes[at + 1] || bytes[at + 2])
            continue;
        const QByteArray text = edid.mid(at + 5, 13);
        const QString value = QString::fromLatin1(text.left(text.indexOf('\n'))).trimmed();
        if (bytes[at + 3] == 0xfc)
            monitor.model = value;
        else if (bytes[at + 3] == 0xff)
            monitor.serial = value;
    }
    return monitor;
}

std::optional<DrmOutput::Display> DrmOutput::probe(int card) {
    drmModeRes *resources = drmModeGetResources(card);
    if (!resources)
        return {};
    const auto freeResources = qScopeGuard([&] { drmModeFreeResources(resources); });
    for (int i = 0; i < resources->count_connectors; ++i) {
        // Asks the display itself; what sysfs says is empty until someone has.
        drmModeConnector *connector = drmModeGetConnector(card, resources->connectors[i]);
        if (!connector)
            continue;
        const auto freeConnector = qScopeGuard([&] { drmModeFreeConnector(connector); });
        if (connector->connection != DRM_MODE_CONNECTED || connector->count_modes == 0)
            continue;

        Display display;
        display.connector = connector->connector_id;
        display.mode = connector->modes[0];
        for (int m = 0; m < connector->count_modes; ++m) {
            if (connector->modes[m].type & DRM_MODE_TYPE_PREFERRED) {
                display.mode = connector->modes[m];
                break;
            }
        }
        for (int e = 0; e < connector->count_encoders && !display.crtc; ++e) {
            drmModeEncoder *encoder = drmModeGetEncoder(card, connector->encoders[e]);
            if (!encoder)
                continue;
            for (int c = 0; c < resources->count_crtcs && !display.crtc; ++c)
                if (encoder->possible_crtcs & 1u << c)
                    display.crtc = resources->crtcs[c];
            drmModeFreeEncoder(encoder);
        }
        if (!display.crtc)
            continue;

        for (int p = 0; p < connector->count_props; ++p) {
            drmModePropertyRes *property = drmModeGetProperty(card, connector->props[p]);
            if (property && !strcmp(property->name, "EDID")) {
                if (auto *blob = drmModeGetPropertyBlob(card, uint32_t(connector->prop_values[p]))) {
                    display.monitor = describe(QByteArray(static_cast<const char *>(blob->data), int(blob->length)));
                    drmModeFreePropertyBlob(blob);
                }
            }
            drmModeFreeProperty(property);
        }
        const char *type = drmModeGetConnectorTypeName(connector->connector_type);
        display.monitor.name = QString("%1-%2").arg(type ? type : "Unknown").arg(connector->connector_type_id);
        display.monitor.size = {display.mode.hdisplay, display.mode.vdisplay};
        display.monitor.direct = true;
        return display;
    }
    return {};
}

void DrmOutput::refresh() {
    QList<Display> displays;
    udev_enumerate *cards = m_udev ? udev_enumerate_new(m_udev) : nullptr;
    if (cards) {
        udev_enumerate_add_match_subsystem(cards, "drm");
        udev_enumerate_add_match_sysname(cards, "card[0-9]*");
        udev_enumerate_add_match_property(cards, "ID_SEAT", seat);
        udev_enumerate_scan_devices(cards);
        for (auto *entry = udev_enumerate_get_list_entry(cards); entry; entry = udev_list_entry_get_next(entry)) {
            udev_device *device = udev_device_new_from_syspath(m_udev, udev_list_entry_get_name(entry));
            const char *node = device ? udev_device_get_devnode(device) : nullptr;
            const QString path = node ? QString::fromLocal8Bit(node) : QString();
            if (device)
                udev_device_unref(device);
            if (path.isEmpty())
                continue;
            const bool open = m_card >= 0 && path == m_display.path;
            const int card = open ? m_card : ::open(path.toLocal8Bit().constData(), O_RDWR | O_CLOEXEC | O_NONBLOCK);
            if (card < 0)
                continue;
            if (auto display = probe(card)) {
                display->path = path;
                displays.append(*display);
            }
            if (!open)
                ::close(card);
        }
        udev_enumerate_unref(cards);
    }

    auto same = [](const Monitor &a, const Monitor &b) { return a.id() == b.id() && a.name == b.name && a.size == b.size; };
    QList<Monitor> monitors;
    for (const Display &display : std::as_const(displays))
        monitors.append(display.monitor);
    m_displays = displays;
    if (std::equal(monitors.begin(), monitors.end(), m_monitors.begin(), m_monitors.end(), same))
        return;
    m_monitors = monitors;
    emit changed();
}

bool DrmOutput::makeBuffer(Buffer &buffer) {
    const uint32_t width = m_display.mode.hdisplay, height = m_display.mode.vdisplay;
    uint64_t offset = 0;
    if (drmModeCreateDumbBuffer(m_card, width, height, 32, 0, &buffer.handle, &buffer.pitch, &buffer.size)
        || drmModeAddFB(m_card, width, height, 24, 32, buffer.pitch, buffer.handle, &buffer.id)
        || drmModeMapDumbBuffer(m_card, buffer.handle, &offset))
        return false;
    void *pixels = mmap(nullptr, buffer.size, PROT_READ | PROT_WRITE, MAP_SHARED, m_card, off_t(offset));
    if (pixels == MAP_FAILED)
        return false;
    buffer.pixels = static_cast<uchar *>(pixels);
    memset(buffer.pixels, 0, buffer.size);
    return true;
}

bool DrmOutput::setMode() {
    return drmModeSetCrtc(m_card, m_display.crtc, m_buffers[m_front].id, 0, 0, &m_display.connector, 1, &m_display.mode) == 0;
}

QSize DrmOutput::start(const QString &name, QString *why) {
    stop();
    const auto found = std::find_if(m_displays.cbegin(), m_displays.cend(), [&](const Display &display) { return display.monitor.name == name; });
    if (found == m_displays.cend()) {
        *why = reason(ENODEV);
        return {};
    }
    m_display = *found;
    m_card = ::open(m_display.path.toLocal8Bit().constData(), O_RDWR | O_CLOEXEC | O_NONBLOCK);
    if (m_card < 0) {
        *why = reason(errno);
        return {};
    }
    // Whoever opens a display first is the one that may draw on it.
    if (!drmIsMaster(m_card) && drmSetMaster(m_card) != 0) {
        *why = tr("another program is using it");
        stop();
        return {};
    }
    if (!makeBuffer(m_buffers[0]) || !makeBuffer(m_buffers[1]) || !setMode()) {
        *why = reason(errno);
        stop();
        return {};
    }
    m_flips = std::make_unique<QSocketNotifier>(m_card, QSocketNotifier::Read);
    connect(m_flips.get(), &QSocketNotifier::activated, this, &DrmOutput::readEvents);
    return m_display.monitor.size;
}

void DrmOutput::stop() {
    m_late.stop();
    m_again.stop();
    if (m_flips) {
        // It may be the one calling.
        m_flips->setEnabled(false);
        m_flips.release()->deleteLater();
    }
    if (m_card < 0)
        return;
    // Turns the display off, rather than leaving the last words on it.
    drmModeSetCrtc(m_card, m_display.crtc, 0, 0, 0, nullptr, 0, nullptr);
    for (Buffer &buffer : m_buffers) {
        if (buffer.pixels)
            munmap(buffer.pixels, buffer.size);
        if (buffer.id)
            drmModeRmFB(m_card, buffer.id);
        if (buffer.handle)
            drmModeDestroyDumbBuffer(m_card, buffer.handle);
        buffer = {};
    }
    ::close(m_card);
    m_card = -1;
    m_front = 0;
}

void DrmOutput::show(const QImage &frame) {
    if (m_card < 0)
        return;
    m_frame = frame;
    const QImage image = frame.convertToFormat(QImage::Format_RGB32);
    const Buffer &next = m_buffers[1 - m_front];
    const size_t line = std::min<size_t>(size_t(image.width()) * 4, next.pitch);
    for (int y = 0; y < std::min<int>(image.height(), m_display.mode.vdisplay); ++y)
        memcpy(next.pixels + size_t(y) * next.pitch, image.constScanLine(y), line);
    m_tries = 0;
    flip();
}

void DrmOutput::flip() {
    if (drmModePageFlip(m_card, m_display.crtc, m_buffers[1 - m_front].id, DRM_MODE_PAGE_FLIP_EVENT, this) == 0) {
        m_front = 1 - m_front;
        m_late.start();
    } else if (errno == EBUSY && ++m_tries < 100) {
        // Still setting the mode, as it is for a moment after taking the display.
        m_again.start();
    } else {
        lose(m_display.monitor.name, reason(errno));
    }
}

void DrmOutput::readEvents() {
    drmEventContext events{};
    events.version = 2;
    events.page_flip_handler = [](int, unsigned, unsigned, unsigned, void *self) { static_cast<DrmOutput *>(self)->m_flipped = true; };
    m_flipped = false;
    if (drmHandleEvent(m_card, &events) != 0) {
        lose(m_display.monitor.name, reason(errno));
    } else if (m_flipped) {
        m_late.stop();
        emit shown();
    }
}

void DrmOutput::lose(const QString &name, const QString &why) {
    stop();
    refresh();
    for (const Monitor &monitor : std::as_const(m_monitors)) {
        if (monitor.name == name) {
            emit failed(why);
            return;
        }
    }
}
