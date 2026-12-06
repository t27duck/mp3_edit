#pragma once

#include <QList>
#include <QPixmap>
#include <QWidget>

class QLabel;
class QListWidget;
class QPushButton;
class TagDocument;

namespace TagLib { namespace ID3v2 { class AttachedPictureFrame; } }

class ArtPanel : public QWidget
{
    Q_OBJECT
public:
    explicit ArtPanel(TagDocument *doc, QWidget *parent = nullptr);

    void refresh();

Q_SIGNALS:
    // Emitted after the panel changed picture frames in the document.
    void picturesChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void setCover();
    void exportCover();
    void removeCover();

    void addPicture();
    void viewPicture();
    void exportPicture();
    void changePictureType();
    void deletePicture();

    TagLib::ID3v2::AttachedPictureFrame *selectedPicture() const;
    void updateButtons();
    void updateCoverPixmap();

    // Shows a file picker and validates the image. Returns false if cancelled or invalid.
    bool pickImage(QByteArray *data, QString *mime);
    void exportFrame(TagLib::ID3v2::AttachedPictureFrame *frame, const QString &baseName);
    void showImage(const QByteArray &data, const QString &title);

    TagDocument *m_doc;
    QLabel *m_cover;
    QLabel *m_coverInfo;
    QPushButton *m_setCover;
    QPushButton *m_exportCover;
    QPushButton *m_removeCover;

    QListWidget *m_others;
    QPushButton *m_add;
    QPushButton *m_view;
    QPushButton *m_export;
    QPushButton *m_changeType;
    QPushButton *m_delete;

    QList<TagLib::ID3v2::AttachedPictureFrame *> m_otherFrames;
    QPixmap m_coverPixmap;
};
