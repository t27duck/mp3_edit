#include "mp3audio.h"

#include <QtEndian>

#include <algorithm>
#include <cstring>

// Background: a Layer III frame is a header, side info, and a slot of "main data"
// bytes. The compressed audio of a frame need not sit in its own slot: it may start
// up to 511 bytes (255 for MPEG-2) back in the slots of earlier frames, as given by
// main_data_begin. Joining the slots of all frames gives one continuous stream in
// which each frame's data occupies a contiguous run. Cutting rebuilds that stream.

namespace {

using uchar_t = unsigned char;

constexpr int kHeaderSize = 4;
constexpr int kLameTagSize = 36;

const uchar_t *bytes(const QByteArray &a)
{
    return reinterpret_cast<const uchar_t *>(a.constData());
}

struct Header {
    bool mpeg1 = false;
    bool crc = false;
    int bitrateIndex = 0;
    int sampleRate = 0;
    int padding = 0;
    int channels = 0;

    static bool parse(const uchar_t *p, Header *h)
    {
        if (p[0] != 0xFF || (p[1] & 0xE0) != 0xE0)
            return false;
        const int version = (p[1] >> 3) & 3; // 0: MPEG-2.5, 2: MPEG-2, 3: MPEG-1
        const int layer = (p[1] >> 1) & 3;   // 1: Layer III
        const int rate = (p[2] >> 2) & 3;
        h->bitrateIndex = p[2] >> 4;
        // Bitrate index 0 is free format, which we don't support.
        if (version == 1 || layer != 1 || rate == 3 || h->bitrateIndex == 0 || h->bitrateIndex == 15)
            return false;
        static const int rates[3] = {44100, 48000, 32000};
        h->mpeg1 = version == 3;
        h->crc = !(p[1] & 1);
        h->sampleRate = rates[rate] >> (version == 3 ? 0 : version == 2 ? 1 : 2);
        h->padding = (p[2] >> 1) & 1;
        h->channels = (p[3] >> 6) == 3 ? 1 : 2;
        return true;
    }

    bool compatible(const Header &o) const
    {
        return mpeg1 == o.mpeg1 && sampleRate == o.sampleRate && channels == o.channels;
    }

    int sideInfoSize() const
    {
        return mpeg1 ? (channels == 1 ? 17 : 32) : (channels == 1 ? 9 : 17);
    }
    int sideInfoOffset() const { return kHeaderSize + (crc ? 2 : 0); }
    int slotOffset() const { return sideInfoOffset() + sideInfoSize(); }
    int maxBackReference() const { return mpeg1 ? 511 : 255; }

    int frameSize(int index) const
    {
        static const int kbps1[15] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320};
        static const int kbps2[15] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160};
        return (mpeg1 ? 144 * kbps1[index] : 72 * kbps2[index]) * 1000 / sampleRate + padding;
    }
    int frameSize() const { return frameSize(bitrateIndex); }
    int slotSize(int index) const { return frameSize(index) - slotOffset(); }
    int slotSize() const { return slotSize(bitrateIndex); }
};

int readBits(const uchar_t *p, int pos, int count)
{
    int v = 0;
    for (int i = 0; i < count; ++i, ++pos)
        v = (v << 1) | ((p[pos >> 3] >> (7 - (pos & 7))) & 1);
    return v;
}

int mainDataBegin(const Header &h, const uchar_t *side)
{
    return h.mpeg1 ? readBits(side, 0, 9) : side[0];
}

void setMainDataBegin(const Header &h, uchar_t *side, int value)
{
    if (h.mpeg1) {
        side[0] = static_cast<uchar_t>(value >> 1);
        side[1] = static_cast<uchar_t>((side[1] & 0x7F) | ((value & 1) << 7));
    } else {
        side[0] = static_cast<uchar_t>(value);
    }
}

// Total size of a frame's compressed data: the sum of all part2_3_length fields.
int mainDataSize(const Header &h, const uchar_t *side)
{
    const int granules = h.mpeg1 ? 2 : 1;
    const int perChannel = h.mpeg1 ? 59 : 63;
    int pos = h.mpeg1 ? (h.channels == 1 ? 18 : 20) : (h.channels == 1 ? 9 : 10);
    int bits = 0;
    for (int i = 0; i < granules * h.channels; ++i, pos += perChannel)
        bits += readBits(side, pos, 12);
    return (bits + 7) / 8;
}

// The CRC protecting the header and side info (polynomial 0x8005, MSB first).
void updateFrameCrc(const Header &h, uchar_t *frame)
{
    if (!h.crc)
        return;
    quint32 crc = 0xFFFF;
    const auto add = [&crc](uchar_t b) {
        crc ^= static_cast<quint32>(b) << 8;
        for (int i = 0; i < 8; ++i)
            crc = (crc & 0x8000) ? ((crc << 1) ^ 0x8005) & 0xFFFF : crc << 1;
    };
    add(frame[2]);
    add(frame[3]);
    for (int i = 0; i < h.sideInfoSize(); ++i)
        add(frame[h.sideInfoOffset() + i]);
    qToBigEndian(static_cast<quint16>(crc), frame + kHeaderSize);
}

// The CRC used inside the LAME tag (polynomial 0x8005, LSB first).
quint16 lameCrc(const uchar_t *p, qsizetype size)
{
    quint32 crc = 0;
    for (qsizetype i = 0; i < size; ++i) {
        crc ^= p[i];
        for (int b = 0; b < 8; ++b)
            crc = (crc & 1) ? (crc >> 1) ^ 0xA001 : crc >> 1;
    }
    return static_cast<quint16>(crc);
}

qsizetype id3v2End(const QByteArray &f)
{
    qsizetype pos = 0;
    while (f.size() - pos >= 10 && std::memcmp(f.constData() + pos, "ID3", 3) == 0) {
        const uchar_t *p = bytes(f) + pos;
        const qsizetype size = (p[6] & 0x7F) << 21 | (p[7] & 0x7F) << 14 | (p[8] & 0x7F) << 7 | (p[9] & 0x7F);
        pos += 10 + size + ((p[5] & 0x10) ? 10 : 0);
    }
    return std::min(pos, f.size());
}

// Start of the ID3v1, Lyrics3v2 and APE tags at the end of the file.
qsizetype findTail(const QByteArray &f, qsizetype start)
{
    qsizetype end = f.size();
    const char *d = f.constData();
    if (end - start >= 128 && std::memcmp(d + end - 128, "TAG", 3) == 0)
        end -= 128;
    for (;;) {
        if (end - start >= 32 && std::memcmp(d + end - 32, "APETAGEX", 8) == 0) {
            // The size field covers the items and footer, but not the optional header.
            const qint64 size = qFromLittleEndian<quint32>(d + end - 32 + 12);
            const quint32 flags = qFromLittleEndian<quint32>(d + end - 32 + 20);
            const qint64 total = size + ((flags & 0x80000000u) ? 32 : 0);
            if (size >= 32 && total <= end - start) {
                end -= total;
                continue;
            }
        }
        if (end - start >= 15 && std::memcmp(d + end - 9, "LYRICS200", 9) == 0) {
            bool ok = false;
            const qint64 total = f.mid(end - 15, 6).toLongLong(&ok) + 15;
            if (ok && total >= 15 && total <= end - start) {
                end -= total;
                continue;
            }
        }
        return end;
    }
}

} // namespace

void Mp3Audio::clear()
{
    *this = Mp3Audio();
}

qint64 Mp3Audio::durationMs() const
{
    return m_sampleRate ? qint64(frameCount()) * m_samplesPerFrame * 1000 / m_sampleRate : 0;
}

bool Mp3Audio::load(const QByteArray &file, QString *error)
{
    clear();
    const auto fail = [&](const QString &message) {
        clear();
        if (error)
            *error = message;
        return false;
    };

    const uchar_t *d = bytes(file);
    const qsizetype searchStart = id3v2End(file);
    const qsizetype end = findTail(file, searchStart);

    // A random byte pair can look like a header, so when out of sync require a
    // run of consecutive frames before trusting one.
    const auto looksLikeFrame = [&](qsizetype pos, const Header *like) {
        Header first;
        for (int i = 0; i < 4; ++i) {
            if (i > 0 && pos == end)
                return true;
            Header h;
            if (end - pos < kHeaderSize || !Header::parse(d + pos, &h))
                return false;
            if ((like && !h.compatible(*like)) || (i > 0 && !h.compatible(first)))
                return false;
            if (i == 0)
                first = h;
            if (h.frameSize() > end - pos)
                return i > 0; // truncated last frame
            pos += h.frameSize();
        }
        return true;
    };

    qsizetype pos = searchStart;
    while (pos < end && !looksLikeFrame(pos, nullptr))
        ++pos;
    if (pos >= end)
        return fail(QStringLiteral("No supported MPEG Layer III audio was found."));

    Header format;
    Header::parse(d + pos, &format);
    m_file = file;
    m_id3v2Size = searchStart;
    m_audioStart = pos;
    m_tailStart = end;
    m_samplesPerFrame = format.mpeg1 ? 1152 : 576;
    m_sampleRate = format.sampleRate;
    m_channels = format.channels;

    qsizetype junk = 0;
    qint64 available = 0; // main data before this is unusable: consumed or missing
    bool first = true;
    while (end - pos >= kHeaderSize) {
        Header h;
        if (!Header::parse(d + pos, &h) || !h.compatible(format)) {
            const qsizetype from = pos;
            do {
                ++pos;
            } while (pos < end && !looksLikeFrame(pos, &format));
            if (pos >= end) {
                // Trailing padding is harmless; a large unreadable remainder is not.
                const QByteArray rest = file.mid(from, end - from);
                if (rest.count('\0') != rest.size())
                    junk += end - from;
                break;
            }
            junk += pos - from;
            available = m_mainData.size();
            continue;
        }
        const int size = h.frameSize();
        if (size > end - pos)
            break; // truncated last frame
        if (size < h.slotOffset())
            return fail(QStringLiteral("The audio stream is damaged."));
        const uchar_t *frame = d + pos;

        if (first) {
            first = false;
            // The Xing tag ignores the CRC in some writers and follows it in others.
            bool isInfo = size >= 40 && std::memcmp(frame + 36, "VBRI", 4) == 0;
            for (int at : {kHeaderSize + h.sideInfoSize(), h.slotOffset()}) {
                if (isInfo || size < at + 8
                    || (std::memcmp(frame + at, "Xing", 4) != 0 && std::memcmp(frame + at, "Info", 4) != 0))
                    continue;
                isInfo = true;
                const quint32 flags = qFromBigEndian<quint32>(frame + at + 4);
                int p = at + 8 + ((flags & 1) ? 4 : 0) + ((flags & 2) ? 4 : 0) + ((flags & 4) ? 100 : 0);
                if ((flags & 8) && size >= p + 4) {
                    m_vbrQuality = qFromBigEndian<quint32>(frame + p);
                    m_hasVbrQuality = true;
                    p += 4;
                }
                if (size >= p + kLameTagSize
                    && (std::memcmp(frame + p, "LAME", 4) == 0 || std::memcmp(frame + p, "Lav", 3) == 0))
                    m_lameTag = file.mid(pos + p, kLameTagSize);
            }
            if (isInfo) {
                pos += size;
                continue;
            }
        }

        const uchar_t *side = frame + h.sideInfoOffset();
        Frame f;
        f.offset = pos;
        f.size = size;
        f.mainData = m_mainData.size() - mainDataBegin(h, side);
        f.mainSize = mainDataSize(h, side);
        m_mainData.append(file.constData() + pos + h.slotOffset(), h.slotSize());
        if (f.mainSize == 0) {
            f.mainData = 0;
        } else if (f.mainData < available || f.mainData + f.mainSize > m_mainData.size()) {
            f.intact = false;
            f.mainData = 0;
            f.mainSize = 0;
        } else {
            available = f.mainData + f.mainSize;
        }
        m_frames.append(f);
        pos += size;
    }

    if (m_frames.isEmpty())
        return fail(QStringLiteral("The file contains no audio frames."));
    if (junk > std::max<qsizetype>(4096, (end - m_audioStart) / 100))
        return fail(QStringLiteral("The audio stream is damaged or changes format partway through."));
    const auto broken = std::count_if(m_frames.cbegin(), m_frames.cend(), [](const Frame &f) { return !f.intact; });
    if (broken > std::max<qsizetype>(4, m_frames.size() / 100))
        return fail(QStringLiteral("The audio stream is damaged."));
    return true;
}

bool Mp3Audio::cut(const QList<FrameRange> &removed, CutResult *result, QString *error) const
{
    *result = CutResult();
    QList<bool> drop(m_frames.size(), false);
    for (const FrameRange &r : removed) {
        for (int i = std::max(0, r.begin); i < std::min(r.end, frameCount()); ++i)
            drop[i] = true;
    }
    if (!drop.contains(false)) {
        if (error)
            *error = QStringLiteral("At least one audio frame must remain.");
        return false;
    }

    struct OutFrame {
        Header header;
        int source;       // index whose header and side info to use
        bool silent;      // write empty side info
        int dataBegin;    // main_data_begin
    };
    QList<OutFrame> out;
    QByteArray stream;    // main data slots of all output frames, joined
    qint64 used = 0;      // end of the last frame's data within stream

    // Pack every frame's data as early as the format allows. That is never later
    // than the original layout, so frames only need more room around joins.
    for (int i = 0; i < frameCount(); ++i) {
        if (drop[i])
            continue;
        const Frame &f = m_frames[i];
        Header h;
        Header::parse(bytes(m_file) + f.offset, &h);

        const auto start = [&] { return std::max<qint64>(used, stream.size() - h.maxBackReference()); };
        // Lowest bitrate at which a frame's slot holds `need` bytes, or 0.
        const auto fit = [](const Header &header, qint64 need) {
            for (int b = header.bitrateIndex; b < 15; ++b) {
                if (header.slotSize(b) >= need)
                    return b;
            }
            return 0;
        };

        int index = fit(h, start() + f.mainSize - stream.size());
        if (!index) {
            // Not even the largest slot is enough, so make room before this frame:
            // enlarge the previous one, or failing that insert a silent one.
            const qint64 extra = start() + f.mainSize - stream.size() - h.slotSize(14);
            int previous = 0;
            if (!out.isEmpty() && extra <= h.maxBackReference())
                previous = fit(out.last().header, out.last().header.slotSize() + extra);
            if (previous) {
                Header &ph = out.last().header;
                if (ph.bitrateIndex != previous) {
                    stream.append(ph.slotSize(previous) - ph.slotSize(), '\0');
                    ph.bitrateIndex = previous;
                    ++result->enlargedFrames;
                }
            }
            index = fit(h, start() + f.mainSize - stream.size());
            if (!index) {
                Header sh = h;
                sh.bitrateIndex = 14;
                used = start();
                out.append({sh, i, true, static_cast<int>(stream.size() - used)});
                result->sourceFrames.append(-1);
                stream.append(sh.slotSize(), '\0');
                index = fit(h, start() + f.mainSize - stream.size());
                if (!index) {
                    if (error)
                        *error = QStringLiteral("The audio after a cut could not be joined.");
                    return false;
                }
            }
        }
        if (index != h.bitrateIndex) {
            h.bitrateIndex = index;
            ++result->enlargedFrames;
        }

        const qint64 at = start();
        out.append({h, i, !f.intact, static_cast<int>(stream.size() - at)});
        result->sourceFrames.append(i);
        stream.append(h.slotSize(), '\0');
        std::memcpy(stream.data() + at, m_mainData.constData() + f.mainData, static_cast<size_t>(f.mainSize));
        used = at + f.mainSize;
    }

    QByteArray audio;
    audio.reserve(stream.size() + out.size() * 38);
    QList<int> sizes;
    sizes.reserve(out.size());
    qsizetype slot = 0;
    bool constantBitrate = true;
    for (const OutFrame &o : std::as_const(out)) {
        const Header &h = o.header;
        QByteArray head = m_file.mid(m_frames[o.source].offset, h.slotOffset());
        auto *p = reinterpret_cast<uchar_t *>(head.data());
        p[2] = static_cast<uchar_t>((p[2] & 0x0F) | (h.bitrateIndex << 4));
        uchar_t *side = p + h.sideInfoOffset();
        if (o.silent)
            std::memset(side, 0, static_cast<size_t>(h.sideInfoSize()));
        setMainDataBegin(h, side, o.dataBegin);
        updateFrameCrc(h, p);
        audio += head;
        audio.append(stream.constData() + slot, h.slotSize());
        slot += h.slotSize();
        sizes.append(h.frameSize());
        constantBitrate = constantBitrate && h.bitrateIndex == out.first().header.bitrateIndex;
    }

    result->id3v2Size = m_id3v2Size;
    result->file = m_file.left(m_audioStart)
        + buildInfoFrame(sizes, audio, constantBitrate, !drop.first(), !drop.last())
        + audio + m_file.mid(m_tailStart);
    return true;
}

QByteArray Mp3Audio::buildInfoFrame(const QList<int> &frameSizes, const QByteArray &audio,
                                    bool constantBitrate, bool keepsStart, bool keepsEnd) const
{
    const uchar_t *model = bytes(audio); // header of the first frame written
    Header h;
    Header::parse(model, &h);
    h.crc = false;
    h.padding = 0;
    const int tagAt = h.slotOffset();
    const int lameAt = tagAt + 120;
    // Prefer the stream's own bitrate so a CBR file stays uniform.
    if (h.frameSize() < lameAt + kLameTagSize) {
        h.bitrateIndex = 1;
        while (h.frameSize() < lameAt + kLameTagSize)
            ++h.bitrateIndex;
    }

    QByteArray frame(h.frameSize(), '\0');
    auto *p = reinterpret_cast<uchar_t *>(frame.data());
    p[0] = model[0];
    p[1] = model[1] | 1; // no CRC
    p[2] = static_cast<uchar_t>((model[2] & 0x0D) | (h.bitrateIndex << 4));
    p[3] = model[3] & 0xCF; // the joint stereo mode varies per frame

    const quint32 total = static_cast<quint32>(frame.size() + audio.size());
    std::memcpy(p + tagAt, constantBitrate ? "Info" : "Xing", 4);
    qToBigEndian<quint32>(m_hasVbrQuality ? 0xF : 0x7, p + tagAt + 4);
    qToBigEndian<quint32>(static_cast<quint32>(frameSizes.size()), p + tagAt + 8);
    qToBigEndian<quint32>(total, p + tagAt + 12);

    // Seek table: file position, in 1/256ths, at each percent of the duration.
    qint64 position = frame.size();
    qsizetype next = 0;
    for (int percent = 0; percent < 100; ++percent) {
        const qsizetype target = frameSizes.size() * percent / 100;
        while (next < target)
            position += frameSizes[next++];
        p[tagAt + 16 + percent] = static_cast<uchar_t>(std::min<qint64>(255, position * 256 / total));
    }

    // Without the quality field, the LAME tag has to move up by four bytes.
    int at = tagAt + 116;
    if (m_hasVbrQuality) {
        qToBigEndian(m_vbrQuality, p + at);
        at += 4;
    }
    if (!m_lameTag.isEmpty()) {
        uchar_t *lame = p + at;
        std::memcpy(lame, m_lameTag.constData(), kLameTagSize);
        if (!constantBitrate && (lame[9] & 0x0F) == 1)
            lame[9] &= 0xF0; // was CBR; now unknown
        // Encoder delay and end padding, 12 bits each.
        if (!keepsStart) {
            lame[21] = 0;
            lame[22] &= 0x0F;
        }
        if (!keepsEnd) {
            lame[22] &= 0xF0;
            lame[23] = 0;
        }
        qToBigEndian(total, lame + 28);
        qToBigEndian(lameCrc(bytes(audio), audio.size()), lame + 32);
        qToBigEndian(lameCrc(p, lame + 34 - p), lame + 34);
    }
    return frame;
}
