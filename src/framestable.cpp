#include "framestable.h"
#include "tagdocument.h"
#include "tagutil.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSet>
#include <QTableWidget>
#include <QVBoxLayout>

#include <attachedpictureframe.h>
#include <commentsframe.h>
#include <id3v2frame.h>
#include <id3v2tag.h>
#include <textidentificationframe.h>
#include <unsynchronizedlyricsframe.h>
#include <urllinkframe.h>

#include <algorithm>

using namespace tagutil;
using namespace TagLib::ID3v2;

namespace {

enum Column { ColId, ColName, ColDescription, ColValue, ColCount };

QString frameName(const QString &id)
{
    static const QHash<QString, QString> names = {
        {QStringLiteral("TIT1"), QStringLiteral("Grouping")},
        {QStringLiteral("TIT2"), QStringLiteral("Title")},
        {QStringLiteral("TIT3"), QStringLiteral("Subtitle")},
        {QStringLiteral("TPE1"), QStringLiteral("Artist")},
        {QStringLiteral("TPE2"), QStringLiteral("Album Artist")},
        {QStringLiteral("TPE3"), QStringLiteral("Conductor")},
        {QStringLiteral("TPE4"), QStringLiteral("Remixer")},
        {QStringLiteral("TALB"), QStringLiteral("Album")},
        {QStringLiteral("TCOM"), QStringLiteral("Composer")},
        {QStringLiteral("TEXT"), QStringLiteral("Lyricist")},
        {QStringLiteral("TCON"), QStringLiteral("Genre")},
        {QStringLiteral("TRCK"), QStringLiteral("Track")},
        {QStringLiteral("TPOS"), QStringLiteral("Disc")},
        {QStringLiteral("TDRC"), QStringLiteral("Recording Date")},
        {QStringLiteral("TDOR"), QStringLiteral("Original Release Date")},
        {QStringLiteral("TDRL"), QStringLiteral("Release Date")},
        {QStringLiteral("TYER"), QStringLiteral("Year")},
        {QStringLiteral("TBPM"), QStringLiteral("BPM")},
        {QStringLiteral("TKEY"), QStringLiteral("Initial Key")},
        {QStringLiteral("TLAN"), QStringLiteral("Language")},
        {QStringLiteral("TLEN"), QStringLiteral("Length (ms)")},
        {QStringLiteral("TPUB"), QStringLiteral("Publisher")},
        {QStringLiteral("TCOP"), QStringLiteral("Copyright")},
        {QStringLiteral("TENC"), QStringLiteral("Encoded By")},
        {QStringLiteral("TSSE"), QStringLiteral("Encoder Settings")},
        {QStringLiteral("TSRC"), QStringLiteral("ISRC")},
        {QStringLiteral("TMED"), QStringLiteral("Media Type")},
        {QStringLiteral("TMOO"), QStringLiteral("Mood")},
        {QStringLiteral("TSOA"), QStringLiteral("Album Sort")},
        {QStringLiteral("TSOP"), QStringLiteral("Artist Sort")},
        {QStringLiteral("TSOT"), QStringLiteral("Title Sort")},
        {QStringLiteral("TSO2"), QStringLiteral("Album Artist Sort")},
        {QStringLiteral("TSOC"), QStringLiteral("Composer Sort")},
        {QStringLiteral("TCMP"), QStringLiteral("Compilation")},
        {QStringLiteral("TXXX"), QStringLiteral("User Text")},
        {QStringLiteral("COMM"), QStringLiteral("Comment")},
        {QStringLiteral("USLT"), QStringLiteral("Lyrics")},
        {QStringLiteral("APIC"), QStringLiteral("Picture")},
        {QStringLiteral("PRIV"), QStringLiteral("Private")},
        {QStringLiteral("UFID"), QStringLiteral("Unique File ID")},
        {QStringLiteral("POPM"), QStringLiteral("Popularimeter")},
        {QStringLiteral("PCNT"), QStringLiteral("Play Counter")},
        {QStringLiteral("WXXX"), QStringLiteral("User URL")},
        {QStringLiteral("WOAR"), QStringLiteral("Artist URL")},
        {QStringLiteral("WOAF"), QStringLiteral("File URL")},
        {QStringLiteral("WCOM"), QStringLiteral("Commercial URL")},
        {QStringLiteral("WCOP"), QStringLiteral("Copyright URL")},
        {QStringLiteral("WPUB"), QStringLiteral("Publisher URL")},
        {QStringLiteral("CHAP"), QStringLiteral("Chapter")},
        {QStringLiteral("CTOC"), QStringLiteral("Table of Contents")},
        {QStringLiteral("GEOB"), QStringLiteral("Encapsulated Object")},
        {QStringLiteral("SYLT"), QStringLiteral("Synced Lyrics")},
        {QStringLiteral("RVA2"), QStringLiteral("Relative Volume")},
    };
    return names.value(id);
}

QString joinFields(const TagLib::StringList &list, int skip = 0)
{
    QStringList out;
    int i = 0;
    for (const auto &s : list) {
        if (i++ >= skip)
            out << toQ(s);
    }
    return out.join(QStringLiteral("; "));
}

struct FrameView {
    QString description;
    QString value;
    bool editable = false;
};

FrameView viewOf(Frame *f)
{
    FrameView v;
    if (auto *ut = dynamic_cast<UserTextIdentificationFrame *>(f)) {
        v.description = toQ(ut->description());
        v.value = joinFields(ut->fieldList(), 1);
        v.editable = true;
    } else if (auto *tf = dynamic_cast<TextIdentificationFrame *>(f)) {
        v.value = joinFields(tf->fieldList());
        if (tf->frameID() == "TCON") {
            const QString resolved = resolveGenre(v.value);
            if (resolved != v.value)
                v.description = resolved;
        }
        v.editable = true;
    } else if (auto *cf = dynamic_cast<CommentsFrame *>(f)) {
        const QString lang = toQ(TagLib::String(cf->language(), TagLib::String::Latin1));
        const QString desc = toQ(cf->description());
        v.description = lang.isEmpty() ? desc : QStringLiteral("[%1] %2").arg(lang, desc).trimmed();
        v.value = toQ(cf->text());
        v.editable = true;
    } else if (auto *lf = dynamic_cast<UnsynchronizedLyricsFrame *>(f)) {
        const QString lang = toQ(TagLib::String(lf->language(), TagLib::String::Latin1));
        const QString desc = toQ(lf->description());
        v.description = lang.isEmpty() ? desc : QStringLiteral("[%1] %2").arg(lang, desc).trimmed();
        v.value = toQ(lf->text());
        v.editable = true;
    } else if (auto *uu = dynamic_cast<UserUrlLinkFrame *>(f)) {
        v.description = toQ(uu->description());
        v.value = toQ(uu->url());
        v.editable = true;
    } else if (auto *ul = dynamic_cast<UrlLinkFrame *>(f)) {
        v.value = toQ(ul->url());
        v.editable = true;
    } else if (auto *pf = dynamic_cast<AttachedPictureFrame *>(f)) {
        v.description = pictureTypeName(pf->type());
        const QString desc = toQ(pf->description());
        if (!desc.isEmpty())
            v.description += QStringLiteral(" — ") + desc;
        v.value = describeImage(toQBytes(pf->picture()), toQ(pf->mimeType()))
                  + QObject::tr("  (edit in the Tags tab)");
    } else {
        v.value = toQ(f->toString());
        if (v.value.isEmpty())
            v.value = QObject::tr("(binary, %1)").arg(formatBytes(f->size()));
    }
    return v;
}

void applyValue(Frame *f, const QString &value)
{
    const TagLib::String s = toT(value);
    if (auto *ut = dynamic_cast<UserTextIdentificationFrame *>(f)) {
        ut->setTextEncoding(TagLib::String::UTF8);
        ut->setText(s);
    } else if (auto *tf = dynamic_cast<TextIdentificationFrame *>(f)) {
        tf->setTextEncoding(TagLib::String::UTF8);
        tf->setText(s);
    } else if (auto *cf = dynamic_cast<CommentsFrame *>(f)) {
        cf->setTextEncoding(TagLib::String::UTF8);
        cf->setText(s);
    } else if (auto *lf = dynamic_cast<UnsynchronizedLyricsFrame *>(f)) {
        lf->setTextEncoding(TagLib::String::UTF8);
        lf->setText(s);
    } else if (auto *uu = dynamic_cast<UserUrlLinkFrame *>(f)) {
        uu->setTextEncoding(TagLib::String::UTF8);
        uu->setUrl(s);
    } else if (auto *ul = dynamic_cast<UrlLinkFrame *>(f)) {
        ul->setUrl(s);
    }
}

} // namespace

FramesTable::FramesTable(TagDocument *doc, QWidget *parent)
    : QWidget(parent)
    , m_doc(doc)
{
    m_table = new QTableWidget(0, ColCount);
    m_table->setHorizontalHeaderLabels({tr("Frame"), tr("Name"), tr("Description"), tr("Value")});
    m_table->horizontalHeader()->setSectionResizeMode(ColId, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(ColName, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(ColDescription, QHeaderView::Interactive);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_table->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    m_table->setWordWrap(false);
    connect(m_table, &QTableWidget::itemChanged, this, &FramesTable::onItemChanged);
    connect(m_table, &QTableWidget::itemSelectionChanged, this, &FramesTable::updateButtons);

    m_edit = new QPushButton(tr("Edit…"));
    m_delete = new QPushButton(tr("Delete"));
    connect(m_edit, &QPushButton::clicked, this, &FramesTable::editSelected);
    connect(m_delete, &QPushButton::clicked, this, &FramesTable::deleteSelected);

    auto *hint = new QLabel(tr("Double-click a value to edit it inline. Multiple values are shown separated by \"; \"."));
    hint->setWordWrap(true);
    hint->setEnabled(false);

    auto *buttons = new QHBoxLayout;
    buttons->addWidget(hint, 1);
    buttons->addWidget(m_edit);
    buttons->addWidget(m_delete);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_table);
    layout->addLayout(buttons);

    refresh();
}

void FramesTable::refresh()
{
    m_loading = true;
    m_table->clearContents();
    m_frames.clear();

    if (auto *tag = m_doc->isOpen() ? m_doc->tag() : nullptr) {
        for (auto *f : tag->frameList())
            m_frames << f;
    }

    m_table->setRowCount(m_frames.size());
    for (int row = 0; row < m_frames.size(); ++row) {
        Frame *f = m_frames.at(row);
        const QString id = toQ(TagLib::String(f->frameID(), TagLib::String::Latin1));
        const FrameView v = viewOf(f);
        const bool multiline = v.value.contains(QLatin1Char('\n'));

        auto readOnly = [](const QString &text) {
            auto *item = new QTableWidgetItem(text);
            item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
            return item;
        };
        m_table->setItem(row, ColId, readOnly(id));
        m_table->setItem(row, ColName, readOnly(frameName(id)));
        m_table->setItem(row, ColDescription, readOnly(v.description));

        QString shown = v.value;
        if (multiline)
            shown = shown.section(QLatin1Char('\n'), 0, 0) + QStringLiteral(" …");
        auto *valueItem = readOnly(shown);
        valueItem->setToolTip(v.value.left(2000));
        if (v.editable && !multiline)
            valueItem->setFlags(valueItem->flags() | Qt::ItemIsEditable);
        if (!v.editable) {
            QFont font = valueItem->font();
            font.setItalic(true);
            valueItem->setFont(font);
        }
        m_table->setItem(row, ColValue, valueItem);
    }
    m_table->resizeColumnToContents(ColDescription);
    if (m_table->columnWidth(ColDescription) > 250)
        m_table->setColumnWidth(ColDescription, 250);

    m_loading = false;
    updateButtons();
}

void FramesTable::updateButtons()
{
    const auto rows = m_table->selectionModel()->selectedRows();
    bool editable = false;
    if (rows.size() == 1) {
        const int row = rows.first().row();
        editable = row < m_frames.size() && viewOf(m_frames.at(row)).editable;
    }
    m_edit->setEnabled(editable);
    m_delete->setEnabled(!rows.isEmpty());
}

void FramesTable::onItemChanged(QTableWidgetItem *item)
{
    if (m_loading || item->column() != ColValue)
        return;
    const int row = item->row();
    if (row < 0 || row >= m_frames.size())
        return;
    applyValue(m_frames.at(row), item->text());
    m_doc->markModified();
    Q_EMIT framesChanged();
}

void FramesTable::editSelected()
{
    const auto rows = m_table->selectionModel()->selectedRows();
    if (rows.size() != 1)
        return;
    const int row = rows.first().row();
    Frame *f = m_frames.value(row);
    if (!f)
        return;
    const FrameView v = viewOf(f);
    if (!v.editable)
        return;

    QDialog dlg(this);
    const QString id = toQ(TagLib::String(f->frameID(), TagLib::String::Latin1));
    dlg.setWindowTitle(tr("Edit %1").arg(id));
    auto *edit = new QPlainTextEdit(v.value);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    auto *layout = new QVBoxLayout(&dlg);
    QString heading = frameName(id).isEmpty() ? id : QStringLiteral("%1 (%2)").arg(frameName(id), id);
    if (!v.description.isEmpty())
        heading += QStringLiteral(" — ") + v.description;
    layout->addWidget(new QLabel(heading));
    layout->addWidget(edit);
    layout->addWidget(buttons);
    dlg.resize(520, 360);

    if (dlg.exec() != QDialog::Accepted || edit->toPlainText() == v.value)
        return;
    applyValue(f, edit->toPlainText());
    m_doc->markModified();
    refresh();
    Q_EMIT framesChanged();
}

void FramesTable::deleteSelected()
{
    const auto rows = m_table->selectionModel()->selectedRows();
    if (rows.isEmpty())
        return;
    QSet<Frame *> toDelete;
    for (const auto &idx : rows) {
        if (Frame *f = m_frames.value(idx.row()))
            toDelete.insert(f);
    }
    for (Frame *f : toDelete)
        m_doc->removeFrame(f);
    refresh();
    Q_EMIT framesChanged();
}
