#include "PlaybackSession.h"
#include "Logging.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace cj {

namespace {
// The shapes offered for Aspect ratio and Crop (empty: automatic / none),
// widest last.
const QStringList kPictureShapes = {QString(), QStringLiteral("16:9"), QStringLiteral("4:3"),
                                   QStringLiteral("1:1"), QStringLiteral("1.85:1"), QStringLiteral("2:1"),
                                   QStringLiteral("21:9"), QStringLiteral("2.35:1"), QStringLiteral("2.39:1")};

QString shapeAfter(const QString& current)
{
    return kPictureShapes.at((kPictureShapes.indexOf(current) + 1) % kPictureShapes.size());
}

// "16:9" or "2.35:1" -> width/height.
double ratioOf(const QString& text)
{
    const QStringList parts = text.split(QLatin1Char(':'));
    const double b = parts.size() > 1 ? parts.at(1).toDouble() : 1.0;
    return b > 0 ? parts.at(0).toDouble() / b : 0.0;
}

// A ratio the target reports, as one of the names the app cycles through
// when it is one of them, else as a number.
QString aspectName(double ratio)
{
    if (ratio <= 0)
        return {};
    for (const QString& name : kPictureShapes)
        if (!name.isEmpty() && qAbs(ratioOf(name) - ratio) < 0.01)
            return name;
    return QString::number(ratio, 'f', 2);
}

struct UpscalerInfo {
    Upscaler upscaler;
    const char* name;
    Capability capability;
};
constexpr UpscalerInfo kUpscalers[] = {
    {Upscaler::Sgsr,      "sgsr",    Capability::UpscaleSgsr},  // lightest first
    {Upscaler::Cas,       "cas",     Capability::UpscaleCas},
    {Upscaler::Fsr,       "fsr",     Capability::UpscaleFsr},
    {Upscaler::Anime4k,   "anime4k", Capability::UpscaleAnime4k},
    {Upscaler::NvidiaVsr, "nvidia",  Capability::UpscaleNvidiaVsr},
    {Upscaler::IntelVsr,  "intel",   Capability::UpscaleIntelVsr},
    {Upscaler::MetalFx,   "metalfx", Capability::UpscaleMetalFx},
};

// Null for "off" and for a name nobody knows.
const UpscalerInfo* upscalerNamed(const QString& name)
{
    const auto it = std::ranges::find_if(kUpscalers, [&](const UpscalerInfo& info) { return name == QLatin1String(info.name); });
    return it == std::end(kUpscalers) ? nullptr : it;
}

// The equalizer's value of that name, or null.
int* equalizerValue(VideoEqualizer& eq, const QString& name)
{
    constexpr std::pair<const char*, int VideoEqualizer::*> values[] = {
        {"brightness", &VideoEqualizer::brightness}, {"contrast", &VideoEqualizer::contrast},
        {"saturation", &VideoEqualizer::saturation}, {"gamma", &VideoEqualizer::gamma}, {"hue", &VideoEqualizer::hue}};
    for (const auto& [known, value] : values)
        if (name == QLatin1String(known))
            return &(eq.*value);
    return nullptr;
}

} // namespace

QStringList PlaybackSession::aspectRatios() const { return kPictureShapes; }
QStringList PlaybackSession::crops() const { return kPictureShapes; }

void PlaybackSession::cycleAspectRatio() { setAspectRatio(shapeAfter(m_aspect)); }
void PlaybackSession::cycleCrop() { setCrop(shapeAfter(m_crop)); }

void PlaybackSession::setAspectRatio(const QString& ratio)
{
    if (hasMedia() && kPictureShapes.contains(ratio) && require(Capability::AspectRatio, "Aspect ratio"))
        send(m_aspect, ratio, &PlaybackTarget::setAspectRatio, &PlaybackSession::aspectRatioChanged);
}

void PlaybackSession::setCrop(const QString& ratio)
{
    if (hasMedia() && kPictureShapes.contains(ratio) && require(Capability::Crop, "Crop"))
        send(m_crop, ratio, &PlaybackTarget::setCrop, &PlaybackSession::cropChanged);
}

namespace {
const QStringList kScreenFits = {QString(), QStringLiteral("crop"), QStringLiteral("stretch")};
}

void PlaybackSession::setScreenFit(const QString& fit)
{
    if (!kScreenFits.contains(fit))
        return;
    // Kept from one video to the next (and between runs, by the app): with
    // nothing playing it is only stored, and the next video starts with it.
    if (!hasMedia()) {
        if (assign(m_screenFit, fit))
            emit screenFitChanged();
        return;
    }
    if (require(Capability::Crop, "Crop"))
        send(m_screenFit, fit, &PlaybackTarget::setScreenFit, &PlaybackSession::screenFitChanged);
}

// Original, Crop to screen, Fit to screen, then Original again.
QString PlaybackSession::cycleScreenFit()
{
    if (!hasMedia() || !m_target->supports(Capability::Crop))
        return {};
    const QString next = kScreenFits.at((kScreenFits.indexOf(m_screenFit) + 1) % kScreenFits.size());
    setScreenFit(next);
    return next;
}

void PlaybackSession::setEqualizer(const VideoEqualizer& eq)
{
    if (require(Capability::VideoEqualizer, "Video equalizer"))
        send(m_eq, eq, &PlaybackTarget::setVideoEqualizer, &PlaybackSession::equalizerChanged);
}

void PlaybackSession::setEqualizer(const QString& name, int value)
{
    VideoEqualizer eq = m_eq;
    if (int* part = equalizerValue(eq, name)) {
        *part = qBound(-100, value, 100);
        setEqualizer(eq);
    }
}

void PlaybackSession::resetEqualizer() { setEqualizer(VideoEqualizer{}); }

void PlaybackSession::setFullScreen(bool on)
{
    send(m_fullScreen, on, &PlaybackTarget::setFullScreen, &PlaybackSession::fullScreenChanged);
}

bool PlaybackSession::keyEvent(int key, int modifiers, const QString& text, bool pressed)
{
    if (!m_target->supports(Capability::NativeKeys))
        return false;
    return m_target->keyEvent(key, Qt::KeyboardModifiers(modifiers), text, pressed);
}

// The target changed a setting by itself (mpv's own keys did): take its word
// for it, without sending it back.
void PlaybackSession::applyTargetSetting(const QString& name, const QVariant& value)
{
    const auto take = [this](auto& field, const auto& now, void (PlaybackSession::*changed)()) {
        if (assign(field, now))
            emit (this->*changed)();
    };
    const double number = value.toDouble();
    if (int* part = equalizerValue(m_eq, name))
        take(*part, value.toInt(), &PlaybackSession::equalizerChanged);
    else if (name == QLatin1String("speed"))
        take(m_speed, number, &PlaybackSession::speedChanged);
    else if (name == QLatin1String("subtitleDelay"))
        take(m_subtitleDelay, number, &PlaybackSession::subtitleDelayChanged);
    else if (name == QLatin1String("audioDelay"))
        take(m_audioDelay, number, &PlaybackSession::audioDelayChanged);
    else if (name == QLatin1String("subtitleScale"))
        take(m_subtitleScale, number, &PlaybackSession::subtitleScaleChanged);
    else if (name == QLatin1String("abLoopA"))
        take(m_abA, number < 0 ? -1.0 : number, &PlaybackSession::abLoopChanged);
    else if (name == QLatin1String("abLoopB"))
        take(m_abB, number < 0 ? -1.0 : number, &PlaybackSession::abLoopChanged);
    else if (name == QLatin1String("aspectRatio"))
        take(m_aspect, aspectName(number), &PlaybackSession::aspectRatioChanged);
    else if (name == QLatin1String("hardwareDecoding"))
        take(m_hardwareDecoding, value.toBool(), &PlaybackSession::hardwareDecodingChanged);
    else if (name == QLatin1String("fullScreen"))
        take(m_fullScreen, value.toBool(), &PlaybackSession::fullScreenChanged);
    else if (name == QLatin1String("upscaler")) {
        const UpscalerInfo* info = upscalerNamed(value.toString());
        take(m_upscaler, info ? info->upscaler : Upscaler::Off, &PlaybackSession::upscalerChanged);
    } else
        qCInfo(lcSession) << "Unknown setting from the target:" << name;
}

void PlaybackSession::setHardwareDecoding(bool enabled)
{
    if (require(Capability::HardwareDecoding, "Hardware decoding switch"))
        send(m_hardwareDecoding, enabled, &PlaybackTarget::setHardwareDecoding, &PlaybackSession::hardwareDecodingChanged);
}

QString PlaybackSession::upscalerName(Upscaler u)
{
    for (const UpscalerInfo& info : kUpscalers)
        if (info.upscaler == u)
            return QString::fromLatin1(info.name);
    return QStringLiteral("off");
}

QStringList PlaybackSession::upscalers() const
{
    QStringList names{QStringLiteral("off")};
    for (const UpscalerInfo& info : kUpscalers)
        if (m_target->supports(info.capability))
            names << QString::fromLatin1(info.name);
    return names;
}

void PlaybackSession::setUpscaler(const QString& name)
{
    const UpscalerInfo* info = upscalerNamed(name);
    if (!info && name != QLatin1String("off")) {
        qCInfo(lcSession) << "Unknown upscaler:" << name;
        return;
    }
    if (info && !require(info->capability, "This upscaler"))
        return;
    if (!assign(m_upscaler, info ? info->upscaler : Upscaler::Off))
        return;
    m_target->setUpscaler(m_upscaler, m_upscaleHeight);
    emit upscalerChanged();
}

void PlaybackSession::setUpscaleHeight(int height)
{
    if (height != 0 && (height < 480 || height > 4320)) {
        qCInfo(lcSession) << "Upscale height out of range:" << height;
        return;
    }
    if (!assign(m_upscaleHeight, height))
        return;
    // Only an upscaler that is on needs to hear about it.
    if (m_upscaler != Upscaler::Off)
        m_target->setUpscaler(m_upscaler, m_upscaleHeight);
    emit upscalerChanged();
}

void PlaybackSession::setIntelVsrCopyback(bool on)
{
    send(m_intelVsrCopyback, on, &PlaybackTarget::setIntelVsrCopyback, &PlaybackSession::intelVsrCopybackChanged);
}

} // namespace cj
