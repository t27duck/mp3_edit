#pragma once

#include <QList>
#include <QMainWindow>

class ArtPanel;
class AudioPanel;
class FramesTable;
class QAction;
class QComboBox;
class QFrame;
class QStackedWidget;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QTabWidget;
class TagDocument;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void openFile();
    bool save();
    bool saveWithCuts();
    bool hasUnsavedChanges() const;
    void about();

    // Returns true if it's OK to discard the current document.
    bool maybeSave();
    bool loadFile(const QString &path);

    void refreshForm();
    void refreshInfo();
    void updateTitle();
    void setEditingEnabled(bool enabled);

    void onTextEdited(const char *frameId, const QString &value);
    void onPairEdited(const char *frameId, QLineEdit *number, QLineEdit *total);

    QWidget *buildForm();

    TagDocument *m_doc;
    QTabWidget *m_tabs;
    ArtPanel *m_art;
    FramesTable *m_frames;
    AudioPanel *m_audio;

    struct TextField {
        const char *frameId;
        QLineEdit *edit;
    };
    QList<TextField> m_textFields;
    QLineEdit *m_track;
    QLineEdit *m_trackTotal;
    QLineEdit *m_disc;
    QLineEdit *m_discTotal;
    QComboBox *m_genre;
    QPlainTextEdit *m_comment;
    QWidget *m_form;

    QLabel *m_audioInfo;
    QLabel *m_tagInfo;
    QLabel *m_placeholder;
    QStackedWidget *m_stack;
    QFrame *m_infoFrame;

    QAction *m_saveAction;
    bool m_loading = false;
};
