/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * This file is part of CARA (Computer Aided Resonance Assignment,
 * see <http://cara.nmr.ch/>).
 */

#include "ScriptView.h"
#include "ScriptEditor3.h"

#include <Gui/FileDialog.h>
#include <Gui/Menu.h>
#include <Root/Application.h>
#include <Root/TextFile.h>
#include <SpecView/DynValueEditor.h>

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QMessageBox>
#include <QTabWidget>
#include <QToolButton>
#include <QtDebug>

#include <fstream>

using namespace Spec;

ACTION_SLOTS_BEGIN(ScriptView)
{ "RunFromFile", &ScriptView::handleRunFromFile },
{ "Duplicate", &ScriptView::handleDuplicate },
{ "ImportScript", &ScriptView::handleImportScript },
{ "ExportScript", &ScriptView::handleExportScript },
{ "ShowScript", &ScriptView::handleOpenScript },
{ "EditScript", &ScriptView::handleEditScript },
{ "EditAtts", &ScriptView::handlEditAtts },
{ "CreateScript", &ScriptView::handleCreateScript },
{ "DeleteScript", &ScriptView::handleDeleteScript },
{ "RenameScript", &ScriptView::handleRenameScript },
{ "CheckScript", &ScriptView::handleCheckScript },
{ "RunScript", &ScriptView::handleRunScript },
{ "ShowFile", &ScriptView::handleShowFile },
ACTION_SLOTS_END(ScriptView)

static const int s_fixed = 1;

struct _ScriptViewItem : public Gui::ListViewItem
{
    _ScriptViewItem(Gui::ListView* p, Spec::Script* s) : ListViewItem(p), d_script(s), d_edit(nullptr) {}
    Root::Ref<Spec::Script> d_script;
    ScriptEditor3* d_edit;
    QString text(int f) const override
    {
        if (f == 0)
            return QString::fromLatin1(d_script->getName());
        return QString();
    }
};

static _ScriptViewItem* _findScript(Gui::ListView* list, Script* script)
{
    for (int i = 0; i < list->count(); ++i) {
        auto* item = static_cast<_ScriptViewItem*>(list->child(i));
        if (item->d_script == script)
            return item;
    }
    return nullptr;
}

ScriptView::ScriptView(QWidget* p, Root::Agent* a, Py::Engine* e, Spec::Repository* r)
    : QSplitter(p), d_py(e), d_rep(r), d_parent(a)
{
    d_rep->addObserver(this);
    d_py->addObserver(this);

    d_scriptList = new Gui::ListView(this);
    d_scriptList->addColumn("Scripts (Python 3)");
    d_scriptList->setMinimumHeight(200);
    d_scriptList->setShowSortIndicator(true);
    d_scriptList->setRootIsDecorated(false);
    for (const auto& kv : d_rep->getScripts())
        new _ScriptViewItem(d_scriptList, kv.second);
    d_scriptList->setSorting(0);
    connect(d_scriptList, SIGNAL(doubleClicked(Gui::ListViewItem*)),
            this, SLOT(onItemDoubleClicked(Gui::ListViewItem*)));
    connect(d_scriptList, SIGNAL(returnPressed(Gui::ListViewItem*)),
            this, SLOT(onItemDoubleClicked(Gui::ListViewItem*)));
    addWidget(d_scriptList);

    d_tab = new QTabWidget(this);
    d_tab->setIconSize(QSize(10, 10));
    d_tab->setElideMode(Qt::ElideRight);
    connect(d_tab, SIGNAL(currentChanged(int)), this, SLOT(onCurrentTabChanged(int)));

    d_closer = new QToolButton(d_tab);
    d_closer->setEnabled(false);
    d_closer->setIcon(QIcon(":/cara/images/close.png"));
    d_closer->setAutoRaise(true);
    connect(d_closer, SIGNAL(clicked()), this, SLOT(onClose()));
    d_tab->setCornerWidget(d_closer);
    addWidget(d_tab);

    addEditor(nullptr);
    auto* edit = static_cast<ScriptEditor3*>(d_tab->widget(0));
    edit->setReadOnly(false);
    d_tab->setTabIcon(0, QIcon(":/cara/images/pen.png"));
    setStretchFactor(0, 3);
    setStretchFactor(1, 7);
}

ScriptView::~ScriptView()
{
    if (d_py)
        d_py->removeObserver(this);
    if (d_rep)
        d_rep->removeObserver(this);
}

Gui::Menu* ScriptView::createPopup()
{
    auto* pop = new Gui::Menu();
    Gui::Menu::item(pop, "Show...", "ShowScript", false);
    Gui::Menu::item(pop, "Edit...", "EditScript", false);
    Gui::Menu::item(pop, "Check Syntax...", "CheckScript", false);
    Gui::Menu::item(pop, "Execute...", "RunScript", false);
    pop->addSeparator();
    Gui::Menu::item(pop, "New...", "CreateScript", false);
    Gui::Menu::item(pop, "Duplicate...", "Duplicate", false);
    Gui::Menu::item(pop, "Rename...", "RenameScript", false);
    Gui::Menu::item(pop, "Delete...", "DeleteScript", false);
    Gui::Menu::item(pop, "Edit Attributes...", "EditAtts", false);
    pop->addSeparator();
    Gui::Menu::item(pop, "Import (.py / .lua)...", "ImportScript", false);
    Gui::Menu::item(pop, "Show File...", "ShowFile", false);
    Gui::Menu::item(pop, "Run from File...", "RunFromFile", false);
    Gui::Menu::item(pop, "Export (.py)...", "ExportScript", false);
    return pop;
}

void ScriptView::onItemDoubleClicked(Gui::ListViewItem* item)
{
    if (!item)
        return;
    auto* svi = static_cast<_ScriptViewItem*>(item);
    if (!svi->d_edit) {
        svi->d_edit = addEditor(svi->d_script);
    } else {
        const int i = tabIndexOf(svi->d_edit);
        if (i != -1)
            d_tab->setCurrentIndex(i);
    }
}

void ScriptView::onCurrentTabChanged(int i)
{
    d_closer->setEnabled(i >= s_fixed);
}

void ScriptView::onClose()
{
    if (d_tab->currentIndex() < s_fixed)
        return;
    Script* cur = nullptr;
    auto* obj = static_cast<ScriptEditor3*>(d_tab->widget(d_tab->currentIndex()));
    for (int i = 0; i < d_scriptList->count(); ++i) {
        auto* svi = static_cast<_ScriptViewItem*>(d_scriptList->child(i));
        if (svi->d_edit == obj) {
            svi->d_edit = nullptr;
            cur = svi->d_script;
            break;
        }
    }
    if (cur && obj->document()->isModified())
        cur->setCode(obj->text().toUtf8().constData());
    d_tab->removeTab(d_tab->currentIndex());
}

void ScriptView::handle(Root::Message& msg)
{
    BEGIN_HANDLER();
    MESSAGE(Script::Added, a, msg)
    {
        new _ScriptViewItem(d_scriptList, a->sender());
    }
    MESSAGE(Script::Removed, a, msg)
    {
        for (int i = 0; i < d_scriptList->count(); ++i) {
            auto* svi = static_cast<_ScriptViewItem*>(d_scriptList->child(i));
            if (svi->d_script == a->sender()) {
                if (svi->d_edit) {
                    const int j = tabIndexOf(svi->d_edit);
                    if (j != -1) {
                        QWidget* w = d_tab->widget(j);
                        d_tab->removeTab(j);
                        delete w;
                    }
                }
                svi->removeMe();
                break;
            }
        }
    }
    MESSAGE(Script::Changed, a, msg)
    {
        Q_UNUSED(a)
    }
    MESSAGE(Repository::Changed, a, msg)
    {
        if (a->d_hint == Repository::AboutToSave) {
            for (int i = 0; i < d_scriptList->count(); ++i) {
                auto* svi = static_cast<_ScriptViewItem*>(d_scriptList->child(i));
                if (svi->d_edit && svi->d_edit->document()->isModified()) {
                    svi->d_script->setCode(svi->d_edit->text().toUtf8().constData());
                    const int j = tabIndexOf(svi->d_edit);
                    if (j != -1)
                        d_tab->setTabText(j, QString::fromLatin1(svi->d_script->getName()));
                }
            }
        }
    }
    MESSAGE(Py::Engine::Update, a, msg)
    {
        switch (a->getType()) {
        case Py::Engine::Print:
        case Py::Engine::Error:
        {
            Root::ReportStatus st(a->d_val1);
            st.sendTo(d_parent);
            break;
        }
        case Py::Engine::LineHit:
        case Py::Engine::BreakHit:
            doDebugHit(a->d_val1, a->d_val2);
            break;
        case Py::Engine::ActiveLevel:
            doActiveLevel(a->d_val1, a->d_val2);
            break;
        default:
            break;
        }
    }
    MESSAGE(Root::Action, a, msg)
    {
        EXECUTE_ACTION(ScriptView, *a);
    }
    END_HANDLER();
}

void ScriptView::handleCreateScript(Root::Action& a)
{
    ACTION_ENABLED_IF(a, true);
    bool ok = false;
    QString res = QInputDialog::getText(this, "New Python Script", "Please enter a unique name:", QLineEdit::Normal, "", &ok);
    if (!ok || res.isEmpty())
        return;

    Script* s = d_rep->addScript(res.toLatin1(), Script::Python);
    if (!s) {
        QMessageBox::critical(this, "New Script", "The selected name was not unique!");
        return;
    }
    d_scriptList->onNotifyInsert();
    _ScriptViewItem* svi = _findScript(d_scriptList, s);
    assert(svi);
    svi->setCurrent();
    ScriptEditor3* editor = addEditor(s);
    editor->setReadOnly(false);
    editor->setFocus();
    svi->d_edit = editor;
    d_tab->setTabIcon(d_tab->currentIndex(), QIcon(":/cara/images/pen.png"));
}

void ScriptView::handleShowFile(Root::Action& a)
{
    ACTION_ENABLED_IF(a, true);
    QString fileName = Gui::getOpenFileName(
        this, tr("Show File"), Root::AppAgent::getCurrentDir(),
        "Scripts (*.py *.lua);;Python Script (*.py);;Lua Script (*.lua);;All Files (*)");
    if (fileName.isNull())
        return;

    QFileInfo info(fileName);
    Root::AppAgent::setCurrentDir(info.absolutePath());

    ScriptEditor3* e = findEditorInTab(fileName);
    if (e) {
        d_tab->setCurrentWidget(e);
    } else {
        createViewFromFile(fileName.toUtf8());
    }
}

ScriptEditor3* ScriptView::addEditor(Spec::Script* s)
{
    auto* e = new ScriptEditor3(d_tab, d_py);
    e->installDefaultPopup();
    QString title = "<Scratchpad>";
    if (s) {
        title = QString::fromLatin1(s->getName());
        e->setText(QString::fromUtf8(s->getCode()));
        e->setName(QChar(':') + title);
        e->updateBreakpoints();
    }
    e->setFocus();
    e->document()->setModified(false);
    e->setReadOnly(true);
    const int i = d_tab->addTab(e, title);
    d_tab->setCurrentIndex(i);
    connect(e, SIGNAL(textChanged()), this, SLOT(onTextChanged()));
    return e;
}

ScriptEditor3* ScriptView::createViewFromFile(const QByteArray& name)
{
    QString path = QString::fromUtf8(name.startsWith('@') ? name.mid(1) : name);
    QFileInfo info(path);
    if (!info.exists())
        return nullptr;
    auto* e = new ScriptEditor3(d_tab, d_py);
    e->installDefaultPopup();
    e->loadFromFile(info.filePath());
    e->setName(QString::fromUtf8(name));
    e->updateBreakpoints();
    e->setReadOnly(true);
    const int i = d_tab->addTab(e, info.fileName());
    d_tab->setCurrentIndex(i);
    e->setFocus();
    return e;
}

void ScriptView::onTextChanged()
{
    const int i = tabIndexOf(sender());
    if (i != -1 && !d_tab->tabText(i).startsWith("*")) {
        d_tab->setTabText(i, "*" + d_tab->tabText(i));
        Root::UpdateMessage msg(d_rep);
        d_rep->traverse(msg);
    }
}

void ScriptView::handleDeleteScript(Root::Action& a)
{
    ACTION_ENABLED_IF(a, d_scriptList->currentItem());
    auto* svi = static_cast<_ScriptViewItem*>(d_scriptList->currentItem());
    if (QMessageBox::question(this, "Delete Script",
                              "Do you really want to delete this script (cannot be undone)?",
                              QMessageBox::Yes | QMessageBox::Cancel) != QMessageBox::Yes)
        return;
    d_rep->remove(svi->d_script);
}

int ScriptView::tabIndexOf(QObject* obj)
{
    for (int i = 1; i < d_tab->count(); ++i) {
        if (d_tab->widget(i) == obj)
            return i;
    }
    return -1;
}

ScriptEditor3* ScriptView::findEditorInTab(const QString& name)
{
    for (int i = 1; i < d_tab->count(); ++i) {
        auto* e = static_cast<ScriptEditor3*>(d_tab->widget(i));
        if (e->getName() == name)
            return e;
    }
    return nullptr;
}

void ScriptView::doDebugHit(const QByteArray& script, int line)
{
    Root::ReportStatus msg;
    ScriptEditor3* curEdit = findEditorByName(script, true);
    if (curEdit) {
        curEdit->setPositionMarker(line - 1);
        msg.setMessage(QString("Break at line %1 of '%2'")
                           .arg(line)
                           .arg(d_tab->tabText(d_tab->currentIndex()))
                           .toUtf8());
    } else {
        setFocus();
        msg.setMessage(QString("Break at line %1 of %2").arg(line).arg(QString::fromUtf8(script)).toUtf8());
    }
    msg.sendTo(d_parent);

    while (d_py->isWaiting()) {
        QApplication::processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents);
    }
    if (curEdit)
        curEdit->setPositionMarker(-1);
}

void ScriptView::doActiveLevel(const QByteArray& script, int line)
{
    ScriptEditor3* curEdit = findEditorByName(script, true);
    if (curEdit)
        curEdit->setCursorPosition(line - 1, 0);
}

ScriptEditor3* ScriptView::findEditorByName(const QByteArray& name, bool open)
{
    if (name.startsWith(':')) {
        auto it = d_rep->getScripts().find(name.mid(1));
        if (it == d_rep->getScripts().end())
            return nullptr;
        _ScriptViewItem* item = _findScript(d_scriptList, it->second);
        if (!item)
            return nullptr;
        if (open)
            onItemDoubleClicked(item);
        return item->d_edit;
    }
    if (name.startsWith('@')) {
        ScriptEditor3* e = findEditorInTab(QString::fromUtf8(name));
        if (e) {
            if (open) d_tab->setCurrentWidget(e);
        } else if (open) {
            e = createViewFromFile(name);
        }
        return e;
    }
    if (name.startsWith('#')) {
        ScriptEditor3* e = findEditorInTab(QString::fromUtf8(name));
        if (e && open)
            d_tab->setCurrentWidget(e);
        return e;
    }
    return nullptr;
}

void ScriptView::handleRenameScript(Root::Action& a)
{
    ACTION_ENABLED_IF(a, d_scriptList->currentItem());
    auto* svi = static_cast<_ScriptViewItem*>(d_scriptList->currentItem());
    bool ok = false;
    QString res = QInputDialog::getText(this, "Rename Script", "Please enter a unique name:",
                                        QLineEdit::Normal, QString::fromLatin1(svi->d_script->getName()), &ok);
    if (!ok || res.isEmpty())
        return;
    if (!d_rep->rename(svi->d_script, res.toLatin1().constData())) {
        QMessageBox::critical(this, "Rename Script", "The selected name was not unique!");
        return;
    }
    const int i = tabIndexOf(svi->d_edit);
    if (i != -1) {
        svi->d_edit->setName(QChar(':') + res);
        if (svi->d_edit->document()->isModified())
            res = "*" + res;
        d_tab->setTabText(i, res);
    }
}

void ScriptView::handleCheckScript(Root::Action& a)
{
    ACTION_ENABLED_IF(a, d_scriptList->currentItem());
    auto* svi = static_cast<_ScriptViewItem*>(d_scriptList->currentItem());
    if (d_py->checkSyntax(QByteArray(svi->d_script->getCode()), ":" + svi->d_script->getName())) {
        QMessageBox::information(this, tr("Checking Syntax"), tr("No syntax errors found."));
    } else {
        QMessageBox::critical(this, tr("Checking Syntax"), QString::fromUtf8(d_py->getLastError()));
    }
}

void ScriptView::handlEditAtts(Root::Action& a)
{
    ACTION_ENABLED_IF(a, d_scriptList->currentItem());
    auto* svi = static_cast<_ScriptViewItem*>(d_scriptList->currentItem());
    DynValueEditor::edit(this, d_rep->findObjectDef(Repository::keyScript), svi->d_script);
}

void ScriptView::handleOpenScript(Root::Action& a)
{
    ACTION_ENABLED_IF(a, d_scriptList->currentItem());
    onItemDoubleClicked(d_scriptList->currentItem());
}

void ScriptView::handleEditScript(Root::Action& a)
{
    ACTION_ENABLED_IF(a, d_scriptList->currentItem());
    onItemDoubleClicked(d_scriptList->currentItem());
    auto* e = static_cast<ScriptEditor3*>(d_tab->currentWidget());
    if (e) {
        e->setReadOnly(false);
        d_tab->setTabIcon(d_tab->currentIndex(), QIcon(":/cara/images/pen.png"));
    }
}

void ScriptView::handleImportScript(Root::Action& a)
{
    ACTION_ENABLED_IF(a, true);
    QString fileName = Gui::getOpenFileName(
        this, tr("Import Python or Lua Script"),
        Root::AppAgent::getCurrentDir(),
        "Scripts (*.py *.lua);;Python Script (*.py);;Lua Script (*.lua);;All Files (*)");
    if (fileName.isEmpty())
        return;

    QFileInfo info(fileName);
    Root::AppAgent::setCurrentDir(info.absolutePath());

    bool ok = false;
    QString res = QInputDialog::getText(this, "Import Script", "Please enter a unique name:",
                                        QLineEdit::Normal, info.baseName(), &ok);
    if (!ok || res.isEmpty())
        return;

    QByteArray code;
    if (!Root::readTextFile(fileName, code)) {
        QMessageBox::critical(this, "Import Script", "Cannot read from selected file!");
        return;
    }

    if (code.length() > 4 && code[0] == char(0x1b) && code[1] == 'L' && code[2] == 'u' && code[3] == 'a') {
        QMessageBox::critical(this, "Import Script", "Cannot import binary compiled Lua bytecode!");
        return;
    }

    if (info.suffix().compare("lua", Qt::CaseInsensitive) == 0) {
        QByteArray converted;
        QStringList warnings;
        if (d_py->convertLuaToPython(code, converted, warnings)) {
            code = converted;
            if (!warnings.isEmpty()) {
                QMessageBox::warning(
                    this, tr("Lua to Python Conversion"),
                    tr("Script was automatically converted from Lua to Python 3 with warnings:\n\n%1")
                        .arg(warnings.join("\n")));
            }
        } else {
            QMessageBox::critical(
                this, tr("Lua to Python Conversion Failed"),
                tr("Failed to convert Lua script:\n%1").arg(warnings.join("\n")));
            return;
        }
    }

    Script* s = d_rep->addScript(res.toLatin1(), Script::Python);
    if (!s) {
        QMessageBox::critical(this, "Import Script", "The selected name was not unique!");
        return;
    }
    s->setCode(code.constData());
    d_scriptList->onNotifyInsert();
    _ScriptViewItem* svi = _findScript(d_scriptList, s);
    assert(svi);
    svi->d_edit = addEditor(s);
    svi->setCurrent();
}

void ScriptView::handleExportScript(Root::Action& a)
{
    ACTION_ENABLED_IF(a, d_scriptList->currentItem());
    auto* svi = static_cast<_ScriptViewItem*>(d_scriptList->currentItem());

    QDir dir(Root::AppAgent::getCurrentDir());
    QString fileName = dir.absoluteFilePath(QString::fromLatin1(svi->d_script->getName()));
    fileName = QFileDialog::getSaveFileName(this, tr("Export Python Script"), fileName,
                                            "Python Script (*.py)", nullptr, QFileDialog::DontConfirmOverwrite);
    if (fileName.isNull())
        return;

    QFileInfo info(fileName);
    if (info.suffix().compare("py", Qt::CaseInsensitive) != 0)
        fileName += ".py";
    info.setFile(fileName);
    if (info.exists()) {
        if (QMessageBox::warning(this, "Save As",
                                 "This file already exists. Do you want to overwrite it?",
                                 QMessageBox::Ok | QMessageBox::Cancel) != QMessageBox::Ok)
            return;
    }
    Root::AppAgent::setCurrentDir(info.absolutePath());
    std::ofstream out(QFile::encodeName(fileName).constData(), std::ios::binary);
    if (!out) {
        QMessageBox::critical(this, "Save As", "Cannot write to selected file!");
        return;
    }
    out << svi->d_script->getCode();
}

void ScriptView::handleDuplicate(Root::Action& a)
{
    ACTION_ENABLED_IF(a, d_scriptList->currentItem());
    auto* svi = static_cast<_ScriptViewItem*>(d_scriptList->currentItem());

    bool ok = false;
    QString res = QInputDialog::getText(this, "Duplicate Script", "Please enter a unique name:",
                                        QLineEdit::Normal, QString::fromLatin1(svi->d_script->getName()), &ok);
    if (!ok || res.isEmpty())
        return;

    Script* s = d_rep->addScript(res.toLatin1(), Script::Python);
    if (!s) {
        QMessageBox::critical(this, "Duplicate Script", "The selected name was not unique!");
        return;
    }
    s->setCode(svi->d_script->getCode());
    d_scriptList->onNotifyInsert();
    svi = _findScript(d_scriptList, s);
    assert(svi);
    svi->d_edit = addEditor(s);
    svi->setCurrent();
}

void ScriptView::handleRunFromFile(Root::Action& a)
{
    ACTION_ENABLED_IF(a, !d_py->isExecuting());
    QString fileName = Gui::getOpenFileName(
        this, tr("Run From File"), Root::AppAgent::getCurrentDir(),
        "Scripts (*.py *.lua);;Python Script (*.py);;Lua Script (*.lua);;All Files (*)");
    if (fileName.isNull())
        return;

    QFileInfo info(fileName);
    Root::AppAgent::setCurrentDir(info.absolutePath());

    if (!d_py->executeFile(QFile::encodeName(fileName))) {
        if (!d_py->isSilent())
            QMessageBox::critical(this, tr("Run From File"), QString::fromUtf8(d_py->getLastError()));
        else
            qWarning() << "ScriptView::handleRunFromFile: silently terminated:" << d_py->getLastError();
    }
}

void ScriptView::handleRunScript(Root::Action& a)
{
    ACTION_ENABLED_IF(a, d_scriptList->currentItem() && !d_py->isExecuting());
    auto* svi = static_cast<_ScriptViewItem*>(d_scriptList->currentItem());

    if (d_py->executeCmd(QByteArray(svi->d_script->getCode()), ":" + svi->d_script->getName()))
        svi->d_script->setCompiled();
    else if (!d_py->isSilent())
        QMessageBox::critical(this, tr("Run Script"), QString::fromUtf8(d_py->getLastError()));
    else
        qWarning() << "ScriptView::handleRunScript: silently terminated:" << d_py->getLastError();
}
