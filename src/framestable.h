#pragma once

#include <QList>
#include <QWidget>

class QPushButton;
class QTableWidget;
class QTableWidgetItem;
class TagDocument;

namespace TagLib { namespace ID3v2 { class Frame; } }

// Raw view of every ID3v2 frame in the tag.
class FramesTable : public QWidget
{
    Q_OBJECT
public:
    explicit FramesTable(TagDocument *doc, QWidget *parent = nullptr);

    void refresh();

Q_SIGNALS:
    // Emitted after the table changed frames in the document.
    void framesChanged();

private:
    void onItemChanged(QTableWidgetItem *item);
    void editSelected();
    void deleteSelected();
    void updateButtons();

    TagDocument *m_doc;
    QTableWidget *m_table;
    QPushButton *m_edit;
    QPushButton *m_delete;
    QList<TagLib::ID3v2::Frame *> m_frames;
    bool m_loading = false;
};
