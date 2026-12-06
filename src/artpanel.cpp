#include "artpanel.h"
#include "tagdocument.h"
#include "tagutil.h"

#include <QApplication>
#include <QBuffer>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QImageReader>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QScrollArea>
#include <QVBoxLayout>

#include <attachedpictureframe.h>

using namespace tagutil;
using TagLib::ID3v2::AttachedPictureFrame;

namespace {
constexpr qint64 kLargeBytes = 1024 * 1024;
constexpr int kLargePixels = 1500;
constexpr int kThumb = 64;

QByteArray frameData(AttachedPictureFrame *f)
{
    return toQBytes(f->picture());
}

QString frameMime(AttachedPictureFrame *f)
{
    QString mime = toQ(f->mimeType());
    if (mime.isEmpty())
        mime = sniffImageMime(frameData(f));
    return mime;
}

QSize imageSize(const QByteArray &data)
{
    QByteArray copy = data;
    QBuffer buf(&copy);
    buf.open(QIODevice::ReadOnly);
    return QImageReader(&buf).size();
}
} // namespace

ArtPanel::ArtPanel(TagDocument *doc, QWidget *parent)
    : QWidget(parent)
    , m_doc(doc)
{
    // --- Front cover ---
    auto *coverBox = new QGroupBox(tr("Front Cover"));
    m_cover = new QLabel;
    m_cover->setAlignment(Qt::AlignCenter);
    m_cover->setMinimumSize(220, 220);
    m_cover->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_cover->setFrameShape(QFrame::StyledPanel);
    m_cover->setToolTip(tr("Click to view full size"));
    m_cover->installEventFilter(this);

    m_coverInfo = new QLabel;
    m_coverInfo->setAlignment(Qt::AlignCenter);
    m_coverInfo->setTextInteractionFlags(Qt::TextSelectableByMouse);

    m_setCover = new QPushButton(tr("Set…"));
    m_exportCover = new QPushButton(tr("Export…"));
    m_removeCover = new QPushButton(tr("Remove"));
    connect(m_setCover, &QPushButton::clicked, this, &ArtPanel::setCover);
    connect(m_exportCover, &QPushButton::clicked, this, &ArtPanel::exportCover);
    connect(m_removeCover, &QPushButton::clicked, this, &ArtPanel::removeCover);

    auto *coverButtons = new QHBoxLayout;
    coverButtons->addWidget(m_setCover);
    coverButtons->addWidget(m_exportCover);
    coverButtons->addWidget(m_removeCover);

    auto *coverLayout = new QVBoxLayout(coverBox);
    coverLayout->addWidget(m_cover, 1);
    coverLayout->addWidget(m_coverInfo);
    coverLayout->addLayout(coverButtons);

    // --- Other pictures ---
    auto *othersBox = new QGroupBox(tr("Other Pictures"));
    m_others = new QListWidget;
    m_others->setIconSize(QSize(kThumb, kThumb));
    m_others->setSelectionMode(QAbstractItemView::SingleSelection);
    m_others->setMinimumHeight(kThumb * 2 + 12);
    connect(m_others, &QListWidget::itemSelectionChanged, this, &ArtPanel::updateButtons);
    connect(m_others, &QListWidget::itemDoubleClicked, this, &ArtPanel::viewPicture);

    m_add = new QPushButton(tr("Add…"));
    m_view = new QPushButton(tr("View"));
    m_export = new QPushButton(tr("Export…"));
    m_changeType = new QPushButton(tr("Type…"));
    m_delete = new QPushButton(tr("Delete"));
    connect(m_add, &QPushButton::clicked, this, &ArtPanel::addPicture);
    connect(m_view, &QPushButton::clicked, this, &ArtPanel::viewPicture);
    connect(m_export, &QPushButton::clicked, this, &ArtPanel::exportPicture);
    connect(m_changeType, &QPushButton::clicked, this, &ArtPanel::changePictureType);
    connect(m_delete, &QPushButton::clicked, this, &ArtPanel::deletePicture);

    auto *otherButtons = new QHBoxLayout;
    otherButtons->addWidget(m_add);
    otherButtons->addWidget(m_view);
    otherButtons->addWidget(m_export);
    otherButtons->addWidget(m_changeType);
    otherButtons->addWidget(m_delete);

    auto *othersLayout = new QVBoxLayout(othersBox);
    othersLayout->addWidget(m_others);
    othersLayout->addLayout(otherButtons);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(coverBox, 3);
    layout->addWidget(othersBox, 1);

    refresh();
}

void ArtPanel::refresh()
{
    // Cover
    auto *front = m_doc->isOpen() ? m_doc->frontCover() : nullptr;
    if (front) {
        const QByteArray data = frameData(front);
        m_coverPixmap.loadFromData(data);
        m_coverInfo->setText(describeImage(data, frameMime(front)));
    } else {
        m_coverPixmap = QPixmap();
        m_coverInfo->setText(m_doc->isOpen() ? tr("No front cover") : QString());
    }
    updateCoverPixmap();

    // Others
    m_others->clear();
    m_otherFrames = m_doc->isOpen() ? m_doc->otherPictures() : QList<AttachedPictureFrame *>();
    for (auto *pf : m_otherFrames) {
        const QByteArray data = frameData(pf);
        QPixmap thumb;
        thumb.loadFromData(data);
        if (!thumb.isNull())
            thumb = thumb.scaled(kThumb, kThumb, Qt::KeepAspectRatio, Qt::SmoothTransformation);

        QString label = pictureTypeName(pf->type());
        const QString desc = toQ(pf->description());
        if (!desc.isEmpty())
            label += QStringLiteral(" — ") + desc;
        label += QLatin1Char('\n') + describeImage(data, frameMime(pf));

        auto *item = new QListWidgetItem(QIcon(thumb), label);
        m_others->addItem(item);
    }

    updateButtons();
}

void ArtPanel::updateButtons()
{
    const bool open = m_doc->isOpen();
    const bool hasCover = open && m_doc->frontCover();
    const bool hasSel = selectedPicture() != nullptr;

    m_setCover->setEnabled(open);
    m_exportCover->setEnabled(hasCover);
    m_removeCover->setEnabled(hasCover);
    m_add->setEnabled(open);
    m_view->setEnabled(hasSel);
    m_export->setEnabled(hasSel);
    m_changeType->setEnabled(hasSel);
    m_delete->setEnabled(hasSel);
}

void ArtPanel::updateCoverPixmap()
{
    if (m_coverPixmap.isNull()) {
        m_cover->setPixmap(QPixmap());
        m_cover->setText(m_doc->isOpen() ? tr("(no image)") : QString());
        m_cover->setCursor(Qt::ArrowCursor);
        return;
    }
    const qreal dpr = devicePixelRatioF();
    const QSize target = m_cover->contentsRect().size() * dpr;
    QPixmap scaled = m_coverPixmap.scaled(target, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    scaled.setDevicePixelRatio(dpr);
    m_cover->setPixmap(scaled);
    m_cover->setCursor(Qt::PointingHandCursor);
}

void ArtPanel::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    updateCoverPixmap();
}

bool ArtPanel::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_cover && event->type() == QEvent::MouseButtonRelease) {
        if (auto *front = m_doc->isOpen() ? m_doc->frontCover() : nullptr)
            showImage(frameData(front), tr("Front Cover"));
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

AttachedPictureFrame *ArtPanel::selectedPicture() const
{
    const int row = m_others->currentRow();
    if (row < 0 || row >= m_otherFrames.size() || m_others->selectedItems().isEmpty())
        return nullptr;
    return m_otherFrames.at(row);
}

bool ArtPanel::pickImage(QByteArray *data, QString *mime)
{
    const QString startDir = QFileInfo(m_doc->path()).absolutePath();
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Choose Image"), startDir, tr("Images (*.jpg *.jpeg *.png *.JPG *.JPEG *.PNG)"));
    if (path.isEmpty())
        return false;

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        QMessageBox::critical(this, tr("Open Image"), tr("Could not read %1:\n%2").arg(path, f.errorString()));
        return false;
    }
    *data = f.readAll();
    *mime = sniffImageMime(*data);
    const QSize size = imageSize(*data);
    if (mime->isEmpty() || !size.isValid()) {
        QMessageBox::critical(this, tr("Open Image"), tr("%1 is not a valid JPEG or PNG image.").arg(QFileInfo(path).fileName()));
        return false;
    }

    if (data->size() > kLargeBytes || size.width() > kLargePixels || size.height() > kLargePixels) {
        const auto answer = QMessageBox::warning(
            this, tr("Large Image"),
            tr("This image is %1×%2 and %3.\n\n"
               "Large embedded images bloat the MP3 and some players or car stereos "
               "fail to display them. Embed it anyway?")
                .arg(size.width()).arg(size.height()).arg(formatBytes(data->size())),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
        if (answer != QMessageBox::Yes)
            return false;
    }
    return true;
}

void ArtPanel::exportFrame(AttachedPictureFrame *frame, const QString &baseName)
{
    const QString mime = frameMime(frame);
    const QString dir = QFileInfo(m_doc->path()).absolutePath();
    const QString suggested = dir + QLatin1Char('/') + baseName + QLatin1Char('.') + mimeExtension(mime);
    const QString path = QFileDialog::getSaveFileName(this, tr("Export Image"), suggested);
    if (path.isEmpty())
        return;

    QFile f(path);
    const QByteArray data = frameData(frame);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(data) != data.size()) {
        QMessageBox::critical(this, tr("Export Image"), tr("Could not write %1:\n%2").arg(path, f.errorString()));
    }
}

void ArtPanel::showImage(const QByteArray &data, const QString &title)
{
    QPixmap pix;
    if (!pix.loadFromData(data)) {
        QMessageBox::warning(this, title, tr("The embedded image could not be decoded."));
        return;
    }

    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("%1 — %2").arg(title, describeImage(data, sniffImageMime(data))));

    auto *label = new QLabel;
    label->setPixmap(pix);
    auto *scroll = new QScrollArea;
    scroll->setWidget(label);
    scroll->setAlignment(Qt::AlignCenter);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    auto *layout = new QVBoxLayout(&dlg);
    layout->addWidget(scroll);
    layout->addWidget(buttons);

    const QSize avail = (screen() ? screen()->availableSize() : QSize(1280, 800)) * 0.85;
    dlg.resize(QSize(pix.width() + 40, pix.height() + 80).boundedTo(avail));
    dlg.exec();
}

// --- Cover actions ---

void ArtPanel::setCover()
{
    QByteArray data;
    QString mime;
    if (!pickImage(&data, &mime))
        return;
    m_doc->setFrontCover(data, mime);
    refresh();
    Q_EMIT picturesChanged();
}

void ArtPanel::exportCover()
{
    if (auto *front = m_doc->frontCover())
        exportFrame(front, QStringLiteral("cover"));
}

void ArtPanel::removeCover()
{
    if (auto *front = m_doc->frontCover()) {
        m_doc->removeFrame(front);
        refresh();
        Q_EMIT picturesChanged();
    }
}

// --- Other picture actions ---

static bool chooseType(QWidget *parent, const QString &title, int current, bool allowFront, int *result)
{
    QStringList names;
    QList<int> types;
    for (int t = 0; t < pictureTypeCount(); ++t) {
        if (!allowFront && t == AttachedPictureFrame::FrontCover)
            continue;
        names << pictureTypeName(t);
        types << t;
    }
    bool ok = false;
    const int currentIndex = qMax(0, types.indexOf(current));
    const QString chosen = QInputDialog::getItem(parent, title, QObject::tr("Picture type:"), names, currentIndex, false, &ok);
    if (!ok)
        return false;
    *result = types.at(names.indexOf(chosen));
    return true;
}

void ArtPanel::addPicture()
{
    int type = AttachedPictureFrame::BackCover;
    if (!chooseType(this, tr("Add Picture"), type, false, &type))
        return;
    QByteArray data;
    QString mime;
    if (!pickImage(&data, &mime))
        return;
    m_doc->addPicture(data, mime, type);
    refresh();
    Q_EMIT picturesChanged();
}

void ArtPanel::viewPicture()
{
    if (auto *pf = selectedPicture())
        showImage(frameData(pf), pictureTypeName(pf->type()));
}

void ArtPanel::exportPicture()
{
    if (auto *pf = selectedPicture()) {
        QString base = pictureTypeName(pf->type()).toLower();
        base.replace(QRegularExpression(QStringLiteral("[^a-z0-9]+")), QStringLiteral("-"));
        while (base.endsWith(QLatin1Char('-')))
            base.chop(1);
        exportFrame(pf, base);
    }
}

void ArtPanel::changePictureType()
{
    auto *pf = selectedPicture();
    if (!pf)
        return;
    int type = pf->type();
    if (!chooseType(this, tr("Change Picture Type"), type, true, &type) || type == pf->type())
        return;

    if (type == AttachedPictureFrame::FrontCover) {
        if (auto *front = m_doc->frontCover()) {
            const auto answer = QMessageBox::question(
                this, tr("Replace Front Cover"),
                tr("The file already has a front cover. Replace it with this picture?\n\n"
                   "The current front cover will be deleted."),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
            if (answer != QMessageBox::Yes)
                return;
            m_doc->removeFrame(front);
        }
    }
    m_doc->setPictureType(pf, type);
    refresh();
    Q_EMIT picturesChanged();
}

void ArtPanel::deletePicture()
{
    if (auto *pf = selectedPicture()) {
        m_doc->removeFrame(pf);
        refresh();
        Q_EMIT picturesChanged();
    }
}
