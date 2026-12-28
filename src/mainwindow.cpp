#include "mainwindow.h"
#include "artpanel.h"
#include "audiopanel.h"
#include "cutsaver.h"
#include "framestable.h"
#include "tagdocument.h"
#include "tagutil.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QIntValidator>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTabWidget>
#include <QVBoxLayout>

using namespace tagutil;

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_doc(new TagDocument(this))
{
    // --- Menu ---
    auto *fileMenu = menuBar()->addMenu(tr("&File"));
    auto *openAction = fileMenu->addAction(tr("&Open…"), this, &MainWindow::openFile);
    openAction->setShortcut(QKeySequence::Open);
    m_saveAction = fileMenu->addAction(tr("&Save"), this, &MainWindow::save);
    m_saveAction->setShortcut(QKeySequence::Save);
    fileMenu->addSeparator();
    auto *quitAction = fileMenu->addAction(tr("&Quit"), this, &QWidget::close);
    quitAction->setShortcut(QKeySequence::Quit);

    auto *helpMenu = menuBar()->addMenu(tr("&Help"));
    helpMenu->addAction(tr("&About MP3 Edit"), this, &MainWindow::about);

    // --- Tags tab: form | art ---
    m_form = buildForm();
    m_art = new ArtPanel(m_doc);
    connect(m_art, &ArtPanel::picturesChanged, this, [this] { m_frames->refresh(); });

    auto *splitter = new QSplitter(Qt::Horizontal);
    splitter->addWidget(m_form);
    splitter->addWidget(m_art);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    splitter->setChildrenCollapsible(false);

    // --- All Frames tab ---
    m_frames = new FramesTable(m_doc);
    connect(m_frames, &FramesTable::framesChanged, this, [this] {
        refreshForm();
        m_art->refresh();
    });

    m_audio = new AudioPanel;
    connect(m_audio, &AudioPanel::cutsChanged, this, &MainWindow::updateTitle);

    m_tabs = new QTabWidget;
    m_tabs->addTab(splitter, tr("Tags"));
    m_tabs->addTab(m_frames, tr("All Frames"));
    m_tabs->addTab(m_audio, tr("Audio"));
    connect(m_tabs, &QTabWidget::currentChanged, this, [this](int index) {
        if (m_tabs->widget(index) == m_frames)
            m_frames->refresh();
    });

    // --- Placeholder shown before a file is opened ---
    m_placeholder = new QLabel(tr("Open an MP3 file to get started.\n\nFile → Open (%1)")
                                   .arg(QKeySequence(QKeySequence::Open).toString(QKeySequence::NativeText)));
    m_placeholder->setAlignment(Qt::AlignCenter);
    m_placeholder->setEnabled(false);

    m_stack = new QStackedWidget;
    m_stack->addWidget(m_placeholder);
    m_stack->addWidget(m_tabs);

    // --- Info strip ---
    m_audioInfo = new QLabel;
    m_audioInfo->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_tagInfo = new QLabel;
    m_tagInfo->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_tagInfo->setWordWrap(true);

    m_infoFrame = new QFrame;
    m_infoFrame->setFrameShape(QFrame::StyledPanel);
    auto *infoLayout = new QVBoxLayout(m_infoFrame);
    infoLayout->setContentsMargins(8, 4, 8, 4);
    infoLayout->setSpacing(2);
    infoLayout->addWidget(m_audioInfo);
    infoLayout->addWidget(m_tagInfo);

    auto *central = new QWidget;
    auto *centralLayout = new QVBoxLayout(central);
    centralLayout->addWidget(m_stack, 1);
    centralLayout->addWidget(m_infoFrame);
    setCentralWidget(central);

    connect(m_doc, &TagDocument::modifiedChanged, this, [this] { updateTitle(); });
    setEditingEnabled(false);
    updateTitle();
    resize(960, 640);
}

QWidget *MainWindow::buildForm()
{
    auto *widget = new QWidget;
    auto *form = new QFormLayout(widget);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    auto addText = [&](const QString &label, const char *frameId) {
        auto *edit = new QLineEdit;
        edit->setClearButtonEnabled(true);
        form->addRow(label, edit);
        m_textFields.append({frameId, edit});
        connect(edit, &QLineEdit::textChanged, this, [this, frameId](const QString &text) {
            onTextEdited(frameId, text);
        });
    };

    auto makePair = [&](const QString &label, const char *frameId, QLineEdit **number, QLineEdit **total) {
        *number = new QLineEdit;
        *total = new QLineEdit;
        for (auto *e : {*number, *total}) {
            e->setValidator(new QIntValidator(0, 9999, e));
            e->setMaximumWidth(80);
        }
        auto *row = new QHBoxLayout;
        row->addWidget(*number);
        row->addWidget(new QLabel(tr("of")));
        row->addWidget(*total);
        row->addStretch(1);
        form->addRow(label, row);
        QLineEdit *n = *number;
        QLineEdit *t = *total;
        connect(n, &QLineEdit::textChanged, this, [this, frameId, n, t] { onPairEdited(frameId, n, t); });
        connect(t, &QLineEdit::textChanged, this, [this, frameId, n, t] { onPairEdited(frameId, n, t); });
    };

    addText(tr("Title:"), "TIT2");
    addText(tr("Artist:"), "TPE1");
    addText(tr("Album:"), "TALB");
    addText(tr("Album artist:"), "TPE2");
    addText(tr("Year:"), "TDRC");
    makePair(tr("Track:"), "TRCK", &m_track, &m_trackTotal);
    makePair(tr("Disc:"), "TPOS", &m_disc, &m_discTotal);

    m_genre = new QComboBox;
    m_genre->setEditable(true);
    m_genre->setInsertPolicy(QComboBox::NoInsert);
    m_genre->addItem(QString());
    m_genre->addItems(genreNames());
    m_genre->setMaxVisibleItems(20);
    form->addRow(tr("Genre:"), m_genre);
    connect(m_genre, &QComboBox::editTextChanged, this, [this](const QString &text) {
        onTextEdited("TCON", text);
    });

    addText(tr("Composer:"), "TCOM");

    m_comment = new QPlainTextEdit;
    m_comment->setTabChangesFocus(true);
    form->addRow(tr("Comment:"), m_comment);
    connect(m_comment, &QPlainTextEdit::textChanged, this, [this] {
        if (m_loading)
            return;
        m_doc->setComment(m_comment->toPlainText());
    });

    return widget;
}

// ---------------------------------------------------------------------------

void MainWindow::onTextEdited(const char *frameId, const QString &value)
{
    if (m_loading)
        return;
    m_doc->setText(frameId, value.trimmed());
}

void MainWindow::onPairEdited(const char *frameId, QLineEdit *number, QLineEdit *total)
{
    if (m_loading)
        return;
    const QString n = number->text().trimmed();
    const QString t = total->text().trimmed();
    QString value = n;
    if (!t.isEmpty())
        value = n + QLatin1Char('/') + t;
    m_doc->setText(frameId, value);
}

void MainWindow::refreshForm()
{
    m_loading = true;
    for (const auto &field : m_textFields) {
        const QString value = m_doc->text(field.frameId);
        if (field.edit->text() != value)
            field.edit->setText(value);
    }

    auto setPair = [this](const char *frameId, QLineEdit *number, QLineEdit *total) {
        const QString raw = m_doc->text(frameId);
        number->setText(raw.section(QLatin1Char('/'), 0, 0).trimmed());
        total->setText(raw.contains(QLatin1Char('/')) ? raw.section(QLatin1Char('/'), 1, 1).trimmed() : QString());
    };
    setPair("TRCK", m_track, m_trackTotal);
    setPair("TPOS", m_disc, m_discTotal);

    // Genre: show friendly names for numeric genres, but only rewrite the tag if the user edits.
    const QString rawGenre = m_doc->text("TCON");
    QStringList genres;
    for (const QString &g : rawGenre.split(QStringLiteral("; "), Qt::SkipEmptyParts))
        genres << resolveGenre(g);
    const QString genre = genres.join(QStringLiteral("; "));
    if (m_genre->currentText() != genre)
        m_genre->setEditText(genre);

    const QString comment = m_doc->comment();
    if (m_comment->toPlainText() != comment)
        m_comment->setPlainText(comment);

    m_loading = false;
}

void MainWindow::refreshInfo()
{
    if (!m_doc->isOpen()) {
        m_audioInfo->clear();
        m_tagInfo->clear();
        return;
    }
    const AudioInfo info = m_doc->audioInfo();
    m_audioInfo->setText(info.summary);

    QString tagLine = tr("Tag on disk: %1 (saved as ID3v2.4)").arg(info.tagVersion);
    tagLine += QStringLiteral("   ·   ");
    tagLine += info.id3v1.isEmpty() ? tr("ID3v1: none") : tr("ID3v1 (left untouched): %1").arg(info.id3v1);
    if (m_doc->isReadOnly())
        tagLine += QStringLiteral("   ·   ") + tr("File is read-only");
    m_tagInfo->setText(tagLine);
    m_tagInfo->setToolTip(info.id3v1Details);
}

void MainWindow::updateTitle()
{
    // Qt appends the application display name ("MP3 Edit") on Linux desktops.
    if (!m_doc->isOpen()) {
        setWindowTitle(QString());
        setWindowModified(false);
    } else {
        setWindowTitle(QFileInfo(m_doc->path()).fileName() + QStringLiteral("[*]"));
        setWindowModified(hasUnsavedChanges());
    }
    // Cuts are saved to a file of the user's choosing, so a read-only source is fine.
    const bool cuts = !m_audio->cuts().isEmpty();
    m_saveAction->setText(cuts ? tr("&Save As…") : tr("&Save"));
    m_saveAction->setEnabled(m_doc->isOpen() && (cuts || !m_doc->isReadOnly()));
}

void MainWindow::setEditingEnabled(bool enabled)
{
    m_stack->setCurrentWidget(enabled ? static_cast<QWidget *>(m_tabs) : m_placeholder);
    m_infoFrame->setVisible(enabled);
}

// ---------------------------------------------------------------------------

bool MainWindow::loadFile(const QString &path)
{
    QString error;
    if (!m_doc->open(path, &error)) {
        QMessageBox::critical(this, tr("Open File"),
                              tr("Could not open %1:\n%2").arg(QFileInfo(path).fileName(), error));
        return false;
    }
    refreshForm();
    m_art->refresh();
    m_frames->refresh();
    refreshInfo();
    m_audio->setFile(path);
    setEditingEnabled(true);
    updateTitle();
    return true;
}

void MainWindow::openFile()
{
    if (!maybeSave())
        return;
    QString dir = m_doc->isOpen() ? QFileInfo(m_doc->path()).absolutePath()
                                  : QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
    if (!QFileInfo(dir).isDir())
        dir = QDir::homePath();
    const QString path = QFileDialog::getOpenFileName(this, tr("Open MP3 File"), dir,
                                                      tr("MP3 files (*.mp3 *.MP3);;All files (*)"));
    if (path.isEmpty())
        return;
    loadFile(path);
}

bool MainWindow::save()
{
    if (!m_doc->isOpen())
        return false;
    if (!m_audio->cuts().isEmpty())
        return saveWithCuts();
    QString error;
    m_audio->pauseLoading();
    const bool saved = m_doc->save(&error);
    if (m_doc->isOpen())
        m_audio->resumeLoading();
    else
        m_audio->setFile(QString());
    if (!saved) {
        QMessageBox::critical(this, tr("Save File"),
                              tr("Could not save %1:\n%2").arg(QFileInfo(m_doc->path()).fileName(), error));
        if (!m_doc->isOpen()) {
            // Reopen after a failed save left us closed.
            setEditingEnabled(false);
            updateTitle();
        }
        return false;
    }
    refreshForm();
    m_art->refresh();
    m_frames->refresh();
    refreshInfo();
    updateTitle();
    return true;
}

bool MainWindow::saveWithCuts()
{
    const QStringList timed = m_doc->timedFrames();
    if (!timed.isEmpty()
        && QMessageBox::warning(this, tr("Save Edited Audio"),
                                tr("This file has tags tied to positions in the audio, such as chapters or "
                                   "synchronized lyrics (%1). They will be kept, but will no longer line up "
                                   "after the cuts.\n\nSave anyway?").arg(timed.join(QStringLiteral(", "))),
                                QMessageBox::Save | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Save)
        return false;

    const QString source = m_doc->path();
    QFileDialog dialog(this, tr("Save Edited Audio As"), QFileInfo(source).absolutePath(),
                       tr("MP3 files (*.mp3 *.MP3);;All files (*)"));
    dialog.setAcceptMode(QFileDialog::AcceptSave); // asks before overwriting
    dialog.setDefaultSuffix(QStringLiteral("mp3"));
    dialog.selectFile(suggestCutPath(source));
    if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty())
        return false;
    const QString path = dialog.selectedFiles().constFirst();

    if (QFileInfo(path) == QFileInfo(source)) {
        QMessageBox box(QMessageBox::Warning, tr("Replace Original"),
                        tr("Replace the original %1? The parts you cut will be permanently lost.")
                            .arg(QFileInfo(source).fileName()),
                        QMessageBox::Cancel, this);
        const auto *replace = box.addButton(tr("Replace Original"), QMessageBox::DestructiveRole);
        box.setDefaultButton(QMessageBox::Cancel);
        box.exec();
        if (box.clickedButton() != static_cast<const QAbstractButton *>(replace))
            return false;
    }

    QString error;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool saved = saveCutFile(*m_doc, m_audio->audio(), m_audio->cuts().removed(), path, &error);
    QApplication::restoreOverrideCursor();
    if (!saved) {
        QMessageBox::critical(this, tr("Save File"),
                              tr("Could not save %1:\n%2").arg(QFileInfo(path).fileName(), error));
        return false;
    }
    return loadFile(path); // continue with the new file; its cuts start out empty
}

bool MainWindow::hasUnsavedChanges() const
{
    return m_doc->isOpen() && (m_doc->isModified() || !m_audio->cuts().isEmpty());
}

bool MainWindow::maybeSave()
{
    if (!hasUnsavedChanges())
        return true;
    const auto answer = QMessageBox::warning(
        this, tr("Unsaved Changes"),
        tr("%1 has unsaved changes. Save them?").arg(QFileInfo(m_doc->path()).fileName()),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (answer == QMessageBox::Save)
        return save();
    return answer == QMessageBox::Discard;
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (maybeSave())
        event->accept();
    else
        event->ignore();
}

void MainWindow::about()
{
    QMessageBox::about(this, tr("About MP3 Edit"),
                       tr("<h3>MP3 Edit %1</h3>"
                          "<p>View and edit ID3 tags and embedded album art of MP3 files, and cut parts out of their audio.</p>"
                          "<p>Built with Qt %2 and TagLib.</p>")
                           .arg(QStringLiteral(MP3EDIT_VERSION), QString::fromLatin1(qVersion())));
}
