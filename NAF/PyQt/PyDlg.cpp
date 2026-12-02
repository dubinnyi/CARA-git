/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * Python 3 (pybind11) bindings for `cara.dlg`: standard Qt 6 dialogs,
 * declarative `cara.dlg.form(...)`, `cara.dlg.progress(...)` context manager,
 * and legacy CARA `dlg.*` functions.
 */

#include <PyScript/PyCompat.h>
#include <PyScript/PyEngine.h>
#include <PyScript/PyModules.h>
#include <PyQt/PyPlot.h>

#include <Root/Application.h>
#include <Root/MessageLog.h>
#include <Root/Object.h>
#include <Lexi/Viewport.h>
#include <Spec/Repository.h>
#include <SpecView/DynValueEditor.h>
#include <Gui/FileDialog.h>

#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProgressDialog>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <stdexcept>
#include <vector>

namespace Py
{
using namespace Spec;

static QPointer<QProgressDialog> s_progress;
static int s_progressDepth = 0;

static int runMsgBox(QMessageBox::Icon icon, const std::string& title, const std::string& msg,
                     py::object b0, py::object b1, py::object b2)
{
    QMessageBox mb(icon, toQString(title), toQString(msg));
    QList<QAbstractButton*> btns;
    int esc = 0;
    if (!b0.is_none())
        btns << mb.addButton(pyToQString(b0), QMessageBox::AcceptRole);
    else
        btns << mb.addButton(QMessageBox::Ok);
    if (!b1.is_none()) {
        btns << mb.addButton(pyToQString(b1), QMessageBox::RejectRole);
        esc = 1;
    }
    if (!b2.is_none()) {
        btns << mb.addButton(pyToQString(b2), QMessageBox::DestructiveRole);
        esc = 2;
    }
    if (esc >= 0 && esc < btns.size())
        mb.setEscapeButton(btns[esc]);
    mb.exec();
    return btns.indexOf(mb.clickedButton()) + 1;
}

class ProgressContext
{
public:
    ProgressContext(const QString& title, const QString& label, int maximum, const QString& cancelText)
        : d_title(title), d_label(label), d_max(maximum), d_cancel(cancelText) {}

    ~ProgressContext() { close(); }

    ProgressContext* enter()
    {
        d_dlg = new QProgressDialog(d_label, d_cancel, 0, d_max);
        d_dlg->setWindowTitle(d_title);
        d_dlg->setWindowModality(Qt::ApplicationModal);
        d_dlg->setAutoClose(false);
        d_dlg->setAutoReset(false);
        d_dlg->setMinimumDuration(0);
        d_dlg->setValue(0);
        if (qApp) qApp->processEvents();
        return this;
    }

    bool update(int value, py::object labelObj)
    {
        if (!d_dlg)
            return false;
        if (qApp) qApp->processEvents();
        d_dlg->setValue(value);
        if (!labelObj.is_none())
            d_dlg->setLabelText(pyToQString(labelObj));
        if (qApp) qApp->processEvents();
        if (d_dlg->wasCanceled()) {
            close();
            return false;
        }
        return true;
    }

    bool wasCanceled() const { return d_dlg ? d_dlg->wasCanceled() : true; }

    void close()
    {
        if (d_dlg) {
            delete d_dlg;
            d_dlg = nullptr;
        }
    }

private:
    QString d_title, d_label, d_cancel;
    int d_max = 100;
    QPointer<QProgressDialog> d_dlg;
};

// Modern declarative form dialog:
// cara.dlg.form("Title", [
//   {"name": "tol", "label": "Tolerance", "type": "float", "default": 0.03, "min": 0.0, "max": 1.0, "decimals": 4},
//   {"name": "count", "label": "Count", "type": "int", "default": 10},
//   {"name": "mode", "label": "Mode", "type": "choice", "options": ["A", "B"], "default": "A"},
//   {"name": "flag", "label": "Enable", "type": "bool", "default": True},
//   {"name": "out", "label": "Output file", "type": "save_file", "filter": "*.csv"},
//   {"name": "inp", "label": "Input file", "type": "open_file", "filter": "*.*"},
//   {"name": "clr", "label": "Color", "type": "color", "default": "#ff0000"},
//   {"name": "notes", "label": "Notes", "type": "multiline", "default": ""},
// ]) -> dict | None
static py::object runDeclarativeForm(const std::string& title, const py::list& fields, bool modalExec)
{
    QDialog dlg;
    dlg.setWindowTitle(toQString(title));
    auto* mainLayout = new QVBoxLayout(&dlg);
    auto* formLayout = new QFormLayout();
    mainLayout->addLayout(formLayout);

    struct FieldBinding {
        std::string name;
        std::string type;
        QWidget* widget = nullptr;
        QString colorValue;
    };
    std::vector<FieldBinding> bindings;
    bindings.reserve(fields.size());

    for (py::handle fh : fields) {
        py::dict fd = fh.cast<py::dict>();
        FieldBinding fb;
        fb.name = fd["name"].cast<std::string>();
        QString label = fd.contains("label") ? pyToQString(fd["label"]) : toQString(fb.name);
        fb.type = fd.contains("type") ? fd["type"].cast<std::string>() : "str";
        py::object defVal = fd.contains("default") ? py::object(fd["default"]) : py::none();

        if (fb.type == "int") {
            auto* sb = new QSpinBox(&dlg);
            sb->setRange(fd.contains("min") ? fd["min"].cast<int>() : -1000000000,
                         fd.contains("max") ? fd["max"].cast<int>() : 1000000000);
            if (fd.contains("step")) sb->setSingleStep(fd["step"].cast<int>());
            if (!defVal.is_none()) sb->setValue(defVal.cast<int>());
            formLayout->addRow(label, sb);
            fb.widget = sb;
        } else if (fb.type == "float" || fb.type == "double") {
            auto* dsb = new QDoubleSpinBox(&dlg);
            dsb->setDecimals(fd.contains("decimals") ? fd["decimals"].cast<int>() : 4);
            dsb->setRange(fd.contains("min") ? fd["min"].cast<double>() : -1e12,
                          fd.contains("max") ? fd["max"].cast<double>() : 1e12);
            if (fd.contains("step")) dsb->setSingleStep(fd["step"].cast<double>());
            if (!defVal.is_none()) dsb->setValue(defVal.cast<double>());
            formLayout->addRow(label, dsb);
            fb.widget = dsb;
        } else if (fb.type == "bool" || fb.type == "checkbox") {
            auto* cb = new QCheckBox(&dlg);
            if (!defVal.is_none()) cb->setChecked(defVal.cast<bool>());
            formLayout->addRow(label, cb);
            fb.widget = cb;
        } else if (fb.type == "choice" || fb.type == "combo") {
            auto* combo = new QComboBox(&dlg);
            if (fd.contains("options")) {
                for (py::handle oh : fd["options"].cast<py::sequence>())
                    combo->addItem(pyToQString(oh));
            }
            if (!defVal.is_none()) {
                int idx = combo->findText(pyToQString(defVal));
                if (idx >= 0) combo->setCurrentIndex(idx);
            }
            formLayout->addRow(label, combo);
            fb.widget = combo;
        } else if (fb.type == "open_file" || fb.type == "save_file") {
            auto* row = new QWidget(&dlg);
            auto* hl = new QHBoxLayout(row);
            hl->setContentsMargins(0, 0, 0, 0);
            auto* le = new QLineEdit(row);
            if (!defVal.is_none()) le->setText(pyToQString(defVal));
            auto* btn = new QPushButton("Browse...", row);
            QString filter = fd.contains("filter") ? pyToQString(fd["filter"]) : "*";
            bool isSave = (fb.type == "save_file");
            QObject::connect(btn, &QPushButton::clicked, &dlg, [le, label, filter, isSave]() {
                QString fn = isSave
                    ? QFileDialog::getSaveFileName(nullptr, label, Root::AppAgent::getCurrentDir(), filter)
                    : Gui::getOpenFileName(nullptr, label, Root::AppAgent::getCurrentDir(), filter);
                if (!fn.isEmpty()) le->setText(fn);
            });
            hl->addWidget(le, 1);
            hl->addWidget(btn);
            formLayout->addRow(label, row);
            fb.widget = le;
        } else if (fb.type == "color") {
            auto* btn = new QPushButton(&dlg);
            QString initClr = defVal.is_none() ? QString("#000000") : pyToQString(defVal);
            btn->setText(initClr);
            btn->setProperty("cara_color", initClr);
            btn->setStyleSheet(QString("background-color: %1;").arg(initClr));
            QObject::connect(btn, &QPushButton::clicked, &dlg, [btn]() {
                QColor c = QColorDialog::getColor(QColor(btn->property("cara_color").toString()), btn);
                if (c.isValid()) {
                    QString nm = c.name();
                    btn->setText(nm);
                    btn->setProperty("cara_color", nm);
                    btn->setStyleSheet(QString("background-color: %1;").arg(nm));
                }
            });
            formLayout->addRow(label, btn);
            fb.widget = btn;
        } else if (fb.type == "multiline" || fb.type == "text") {
            auto* te = new QPlainTextEdit(&dlg);
            if (!defVal.is_none()) te->setPlainText(pyToQString(defVal));
            formLayout->addRow(label, te);
            fb.widget = te;
        } else {
            auto* le = new QLineEdit(&dlg);
            if (!defVal.is_none()) le->setText(pyToQString(defVal));
            formLayout->addRow(label, le);
            fb.widget = le;
        }
        bindings.push_back(std::move(fb));
    }

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    mainLayout->addWidget(buttons);

    if (modalExec) {
        if (dlg.exec() != QDialog::Accepted)
            return py::none();
    }

    py::dict result;
    for (const auto& fb : bindings) {
        py::str k(fb.name);
        if (fb.type == "int") {
            result[k] = py::int_(qobject_cast<QSpinBox*>(fb.widget)->value());
        } else if (fb.type == "float" || fb.type == "double") {
            result[k] = py::float_(qobject_cast<QDoubleSpinBox*>(fb.widget)->value());
        } else if (fb.type == "bool" || fb.type == "checkbox") {
            result[k] = py::bool_(qobject_cast<QCheckBox*>(fb.widget)->isChecked());
        } else if (fb.type == "choice" || fb.type == "combo") {
            result[k] = py::str(toStdUtf8(qobject_cast<QComboBox*>(fb.widget)->currentText()));
        } else if (fb.type == "color") {
            result[k] = py::str(toStdUtf8(fb.widget->property("cara_color").toString()));
        } else if (fb.type == "multiline" || fb.type == "text") {
            result[k] = py::str(toStdUtf8(qobject_cast<QPlainTextEdit*>(fb.widget)->toPlainText()));
        } else {
            result[k] = py::str(toStdUtf8(qobject_cast<QLineEdit*>(fb.widget)->text()));
        }
    }
    return result;
}

void initDlgModule(py::module_& m)
{
    // --- ProgressContext ---
    py::class_<ProgressContext> progCls(m, "Progress");
    progCls.def(py::init([](const std::string& title, const std::string& label, int maxVal, const std::string& cancel) {
        return ProgressContext(toQString(title), toQString(label), maxVal, toQString(cancel));
    }), py::arg("title") = "Progress", py::arg("label") = "", py::arg("maximum") = 100, py::arg("cancel") = "Cancel");
    progCls.def("__enter__", &ProgressContext::enter, py::return_value_policy::reference_internal);
    progCls.def("__exit__", [](ProgressContext& p, py::object, py::object, py::object) { p.close(); return false; });
    progCls.def("update", &ProgressContext::update, py::arg("value"), py::arg("label") = py::none());
    defDual(progCls, "was_canceled", "wasCanceled", &ProgressContext::wasCanceled);
    progCls.def("close", &ProgressContext::close);

    m.def("progress", [](const std::string& title, const std::string& label, int maxVal, const std::string& cancel) {
        return ProgressContext(toQString(title), toQString(label), maxVal, toQString(cancel));
    }, py::arg("title") = "Progress", py::arg("label") = "", py::arg("maximum") = 100, py::arg("cancel") = "Cancel");

    // --- Declarative form dialog ---
    m.def("form", &runDeclarativeForm,
          py::arg("title"), py::arg("fields"), py::arg("_exec") = true);

    // --- Standard input dialogs ---
    defDual(m, "get_text", "getText", [](py::object titleObj, py::object msgObj, py::object valObj, py::args /*extra*/) -> py::object {
        QString title = titleObj.is_none() ? QString("Python Text Input") : pyToQString(titleObj);
        QString msg = msgObj.is_none() ? QString("Please enter a string:") : pyToQString(msgObj);
        QString val = valObj.is_none() ? QString() : pyToQString(valObj);
        bool ok = false;
        QString res = QInputDialog::getText(nullptr, title, msg, QLineEdit::Normal, val, &ok);
        if (ok && !res.isEmpty())
            return py::str(toStdUtf8(res));
        return py::none();
    }, py::arg("title") = py::none(), py::arg("message") = py::none(), py::arg("default") = py::none());

    auto fnGetFloat = [](py::object titleObj, py::object msgObj, py::object valObj, py::args /*extra*/) -> py::object {
        QString title = titleObj.is_none() ? QString("Python Decimal Input") : pyToQString(titleObj);
        QString msg = msgObj.is_none() ? QString("Please enter a decimal number:") : pyToQString(msgObj);
        double val = valObj.is_none() ? 0.0 : pyToDouble(valObj);
        bool ok = false;
        double res = QInputDialog::getDouble(nullptr, title, msg, val, -1e12, 1e12, 4, &ok);
        return ok ? py::object(py::float_(res)) : py::none();
    };
    defDual(m, "get_float", "getDecimal", fnGetFloat,
            py::arg("title") = py::none(), py::arg("message") = py::none(), py::arg("default") = py::none());
    m.def("get_decimal", fnGetFloat,
          py::arg("title") = py::none(), py::arg("message") = py::none(), py::arg("default") = py::none());

    auto fnGetInt = [](py::object titleObj, py::object msgObj, py::object valObj, py::args /*extra*/) -> py::object {
        QString title = titleObj.is_none() ? QString("Python Integer Input") : pyToQString(titleObj);
        QString msg = msgObj.is_none() ? QString("Please enter an integer:") : pyToQString(msgObj);
        int val = valObj.is_none() ? 0 : pyToInt(valObj);
        bool ok = false;
        int res = QInputDialog::getInt(nullptr, title, msg, val, -2147483647, 2147483647, 1, &ok);
        return ok ? py::object(py::int_(res)) : py::none();
    };
    defDual(m, "get_int", "getInteger", fnGetInt,
            py::arg("title") = py::none(), py::arg("message") = py::none(), py::arg("default") = py::none());
    m.def("get_integer", fnGetInt,
          py::arg("title") = py::none(), py::arg("message") = py::none(), py::arg("default") = py::none());

    auto fnGetItem = [](py::object titleObj, py::object msgObj, py::args items) -> py::object {
        QStringList lst;
        if (items.size() == 1 && py::isinstance<py::sequence>(items[0]) && !py::isinstance<py::str>(items[0])) {
            for (py::handle h : items[0].cast<py::sequence>())
                lst << pyToQString(h);
        } else {
            for (py::handle h : items)
                lst << pyToQString(h);
        }
        bool ok = false;
        QString res = QInputDialog::getItem(nullptr, pyToQString(titleObj), pyToQString(msgObj), lst, 0, false, &ok);
        return ok ? py::object(py::str(toStdUtf8(res))) : py::none();
    };
    defDual(m, "get_item", "getSymbol", fnGetItem);
    m.def("get_symbol", fnGetItem);

    // --- Message boxes ---
    defDual(m, "show_info", "showInfo", [](py::object t, py::object msg, py::object b0, py::object b1, py::object b2) {
        return runMsgBox(QMessageBox::Information, toStdUtf8(pyToQString(t)), toStdUtf8(pyToQString(msg)), b0, b1, b2);
    }, py::arg("title"), py::arg("message"), py::arg("b0") = py::none(), py::arg("b1") = py::none(), py::arg("b2") = py::none());
    defDual(m, "show_warning", "showWarning", [](py::object t, py::object msg, py::object b0, py::object b1, py::object b2) {
        return runMsgBox(QMessageBox::Warning, toStdUtf8(pyToQString(t)), toStdUtf8(pyToQString(msg)), b0, b1, b2);
    }, py::arg("title"), py::arg("message"), py::arg("b0") = py::none(), py::arg("b1") = py::none(), py::arg("b2") = py::none());
    defDual(m, "show_error", "showError", [](py::object t, py::object msg, py::object b0, py::object b1, py::object b2) {
        return runMsgBox(QMessageBox::Critical, toStdUtf8(pyToQString(t)), toStdUtf8(pyToQString(msg)), b0, b1, b2);
    }, py::arg("title"), py::arg("message"), py::arg("b0") = py::none(), py::arg("b1") = py::none(), py::arg("b2") = py::none());

    // --- File, color, font dialogs ---
    defDual(m, "get_open_filename", "getOpenFileName", [](py::object title, py::object pattern) -> py::object {
        QString fn = Gui::getOpenFileName(nullptr, pyToQString(title), Root::AppAgent::getCurrentDir(), pyToQString(pattern));
        if (fn.isEmpty())
            return py::none();
        Root::AppAgent::setCurrentDir(QFileInfo(fn).absolutePath().toLocal8Bit().constData());
        return py::str(toStdUtf8(fn));
    }, py::arg("title") = py::str(""), py::arg("pattern") = py::str(""));

    defDual(m, "get_save_filename", "getSaveFileName", [](py::object title, py::object pattern) -> py::object {
        QString fn = QFileDialog::getSaveFileName(nullptr, pyToQString(title), Root::AppAgent::getCurrentDir(), pyToQString(pattern));
        if (fn.isEmpty())
            return py::none();
        Root::AppAgent::setCurrentDir(QFileInfo(fn).absolutePath().toLocal8Bit().constData());
        return py::str(toStdUtf8(fn));
    }, py::arg("title") = py::str(""), py::arg("pattern") = py::str(""));

    defDual(m, "get_current_dir", "getCurrentDir", []() {
        return std::string(Root::AppAgent::getCurrentDir() ? Root::AppAgent::getCurrentDir() : "");
    });
    defDual(m, "set_current_dir", "setCurrentDir", [](const std::string& d) {
        Root::AppAgent::setCurrentDir(toLatin1(d).constData());
    }, py::arg("dir"));

    auto fnColor = [](const std::string& initial) -> py::object {
        QColor c = initial.empty() ? QColor() : QColor(toQString(initial));
        c = QColorDialog::getColor(c);
        return c.isValid() ? py::object(py::str(toStdUtf8(c.name()))) : py::none();
    };
    defDual(m, "get_color", "selectColor", fnColor, py::arg("initial") = "");
    m.def("select_color", fnColor, py::arg("initial") = "");

    auto fnFont = [](const std::string& name, int pt, bool bold, bool italic) {
        bool ok = false;
        QFont f = name.empty() ? QFont() : QFont(toQString(name), pt, bold ? QFont::Bold : QFont::Normal, italic);
        f = QFontDialog::getFont(&ok, f, nullptr);
        if (!ok)
            return py::make_tuple(py::none(), py::none(), py::none(), py::none());
        return py::make_tuple(py::str(toStdUtf8(f.family())), py::int_(f.pointSize()),
                              py::bool_(f.bold()), py::bool_(f.italic()));
    };
    defDual(m, "get_font", "selectFont", fnFont,
            py::arg("name") = "", py::arg("size") = 10, py::arg("bold") = false, py::arg("italic") = false);
    m.def("select_font", fnFont,
          py::arg("name") = "", py::arg("size") = 10, py::arg("bold") = false, py::arg("italic") = false);

    // --- Legacy progress API ---
    defDual(m, "begin_progress", "beginProgress",
            [](const std::string& title, const std::string& label, const std::string& cancel) {
        if (!s_progress) {
            s_progress = new QProgressDialog();
            s_progress->setWindowModality(Qt::ApplicationModal);
            s_progress->setAutoClose(false);
            s_progress->setAutoReset(false);
            s_progress->setMinimumDuration(0);
            s_progress->setValue(0);
            if (!title.empty()) s_progress->setWindowTitle(toQString(title));
            if (!label.empty()) s_progress->setLabelText(toQString(label));
            if (!cancel.empty()) s_progress->setCancelButtonText(toQString(cancel));
            s_progressDepth = 1;
            if (qApp) qApp->processEvents();
        } else {
            ++s_progressDepth;
        }
    }, py::arg("title") = "", py::arg("label") = "", py::arg("cancel") = "Cancel");

    defDual(m, "update_progress", "updateProgress", [](int val, py::object labelObj) {
        if (!s_progress)
            throw std::runtime_error("Forgot to call dlg.begin_progress()");
        if (qApp) qApp->processEvents();
        s_progress->setValue(val);
        if (!labelObj.is_none())
            s_progress->setLabelText(pyToQString(labelObj));
        if (qApp) qApp->processEvents();
        if (s_progress->wasCanceled()) {
            delete s_progress;
            s_progress = nullptr;
            s_progressDepth = 0;
            throw std::runtime_error("Execution canceled by user");
        }
    }, py::arg("value"), py::arg("label") = py::none());

    defDual(m, "end_progress", "endProgress", [](bool kill) {
        if (!s_progress)
            return;
        s_progressDepth = kill ? 0 : (s_progressDepth - 1);
        if (s_progressDepth <= 0) {
            delete s_progress;
            s_progress = nullptr;
            s_progressDepth = 0;
        }
    }, py::arg("kill") = false);

    // --- Message log & cursor helpers ---
    defDual(m, "log_info", "logInfo", [](const std::string& msg) {
        Root::MessageLog::inst()->info("Python", msg.c_str());
    }, py::arg("msg"));
    defDual(m, "log_warning", "logWarning", [](const std::string& msg) {
        Root::MessageLog::inst()->warning("Python", msg.c_str());
    }, py::arg("msg"));
    defDual(m, "log_error", "logError", [](const std::string& msg) {
        Root::MessageLog::inst()->error("Python", msg.c_str());
    }, py::arg("msg"));

    defDual(m, "push_hourglass", "pushHourglass", []() { Lexi::Viewport::pushHourglass(); });
    defDual(m, "push_cursor", "pushCursor", [](int cur) {
        Lexi::Viewport::pushCursor(static_cast<Lexi::Viewport::Cursor>(cur));
    }, py::arg("cursor"));
    defDual(m, "pop_cursor", "popCursor", []() { Lexi::Viewport::popCursor(); });

    defDual(m, "open_attribute_editor", "openAttributeEditor",
            [](Root::Object* obj, py::object classNameObj) {
        if (!obj) throw std::invalid_argument("Object cannot be None");
        Repository* rep = Engine::inst() ? Engine::inst()->getRepository() : nullptr;
        if (!rep) throw std::runtime_error("No active repository");
        ObjectDef* od = nullptr;
        if (!classNameObj.is_none()) {
            QByteArray nm = pyToLatin1(classNameObj);
            od = rep->findObjectDef(nm.constData());
        } else {
            od = rep->findObjectDef(obj->getInstanceName().constData());
        }
        DynValueEditor::edit(nullptr, od, obj);
    }, py::arg("obj"), py::arg("class_name") = py::none());

    // --- Legacy script execution helpers ---
    m.def("doscript", [](const std::string& name) {
        Engine* eng = Engine::inst();
        Repository* rep = eng ? eng->getRepository() : nullptr;
        if (!rep) throw std::runtime_error("No active repository");
        Script* s = rep->getScript(toLatin1(name).constData());
        if (!s) throw std::runtime_error("Cannot find script: " + name);
        QByteArray code(s->getCode());
        if (s->getLang() == Spec::Script::Lua) {
            QByteArray pyCode;
            QStringList warns;
            if (eng->convertLuaToPython(code, pyCode, warns)) {
                s->setLang(Spec::Script::Python);
                s->setCode(pyCode.constData());
                code = pyCode;
            }
        }
        py::dict mainGlobals = py::module_::import("__main__").attr("__dict__");
        py::object builtins = py::module_::import("builtins");
        py::object codeObj = builtins.attr("compile")(std::string(code.constData(), size_t(code.size())), ":" + name, "exec");
        builtins.attr("exec")(codeObj, mainGlobals, mainGlobals);
        s->setCompiled();
    }, py::arg("name"));

    m.def("require", [](const std::string& name) {
        py::module_::import(name.c_str());
    }, py::arg("name"));

    // --- Legacy plot factory aliases on dlg (also available on cara.plot) ---
    defDual(m, "create_canvas", "createCanvas", [](bool showWindow) {
        return CanvasHandle(new CanvasWindow(showWindow));
    }, py::arg("show") = true);
    defDual(m, "create_contour", "createContour", [](py::object bufObj) {
        if (bufObj.is_none()) return ContourPlotObj();
        return ContourPlotObj(bufObj.cast<const Buffer&>());
    }, py::arg("buffer") = py::none());
    defDual(m, "create_slice", "createSlice", [](int dim1, py::object bufObj) {
        if (bufObj.is_none()) return SlicePlotObj(dim1);
        return SlicePlotObj(dim1, bufObj.cast<const Buffer&>());
    }, py::arg("dim") = 1, py::arg("buffer") = py::none());
}

} // namespace Py
