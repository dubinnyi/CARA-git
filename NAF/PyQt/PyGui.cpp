/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * Compact hybrid Qt 6 widget layer (`cara.gui`) for Python 3 scripting:
 * ~15 core widgets matching legacy cara.nmr.ch scripts, safe QPointer handles,
 * GIL-safe signal callbacks, and `widget_ptr() -> int` for optional PySide6 bridging.
 */

#include <PyScript/PyCompat.h>
#include <PyScript/PyEngine.h>
#include <PyScript/PyModules.h>
#include <PyQt/PyWidgetHandle.h>

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QCursor>
#include <QDialog>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTextEdit>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>
#include <QWidget>

#include <map>
#include <memory>
#include <stdexcept>
#include <string>

namespace Py
{
// Event IDs compatible with legacy CARA `gui.event.*`
namespace GuiEvent
{
enum Type {
    Clicked = 1,
    Toggled = 2,
    Changed = 3,
    Return = 4,
    Activated = 5,
    Selection = 6,
    DblClicked = 7,
    RightPressed = 8,
    Closing = 9,
    Show = 10,
    Hide = 11
};
}

// Per-widget persistent Python data store (for legacy widget:getData()), cleaned on widget destruction
static std::map<const QWidget*, py::object>& widgetDataStore()
{
    static std::map<const QWidget*, py::object> store;
    return store;
}

// Helper to safely invoke a Python callback from a Qt signal (adapting arity for Lua-style handlers)
static void invokePyCallback(const std::shared_ptr<py::object>& cbHolder, const py::tuple& args)
{
    if (!cbHolder || !Py_IsInitialized())
        return;
    py::gil_scoped_acquire gil;
    try {
        py::module_ boot = py::module_::import("_cara_bootstrap");
        boot.attr("invoke_callback")(*cbHolder, args);
    } catch (const py::error_already_set& e) {
        try {
            py::module_::import("_cara_bootstrap").attr("record_callback_error")(std::string(e.what()));
        } catch (...) {}
        if (Engine::inst())
            Engine::inst()->error(e.what());
    } catch (const std::exception& e) {
        try {
            py::module_::import("_cara_bootstrap").attr("record_callback_error")(std::string(e.what()));
        } catch (...) {}
        if (Engine::inst())
            Engine::inst()->error(e.what());
    }
}

// Attach a child widget automatically to a parent container's layout (HBox, VBox, Grid, GroupBox)
static void addToParentLayout(QWidget* parent, QWidget* child)
{
    if (!parent || !child)
        return;
    if (auto* spl = qobject_cast<QSplitter*>(parent)) {
        spl->addWidget(child);
        return;
    }
    if (auto* sa = qobject_cast<QScrollArea*>(parent)) {
        sa->setWidget(child);
        return;
    }
    if (auto* sw = qobject_cast<QStackedWidget*>(parent)) {
        sw->addWidget(child);
        return;
    }
    if (QLayout* lay = parent->layout()) {
        if (auto* gl = qobject_cast<QGridLayout*>(lay)) {
            int n = parent->property("cara_grid_n").toInt();
            if (n <= 0) n = 2;
            bool vertical = parent->property("cara_grid_vertical").toBool();
            int idx = parent->property("cara_grid_count").toInt();
            int row = vertical ? (idx % n) : (idx / n);
            int col = vertical ? (idx / n) : (idx % n);
            gl->addWidget(child, row, col);
            parent->setProperty("cara_grid_count", idx + 1);
        } else {
            lay->addWidget(child);
        }
    }
}

static QWidget* parentPtr(py::object parentObj)
{
    if (parentObj.is_none())
        return nullptr;
    return parentObj.cast<WidgetHandle>().check();
}

// Safe ListViewItem handle (wraps QTreeWidgetItem* guarded by its parent QTreeWidget QPointer)
struct ListViewItemHandle
{
    QPointer<QTreeWidget> tree;
    QTreeWidgetItem* item = nullptr;

    ListViewItemHandle() = default;
    ListViewItemHandle(QTreeWidget* t, QTreeWidgetItem* it) : tree(t), item(it) {}

    QTreeWidgetItem* check() const
    {
        if (tree.isNull() || !item)
            throw std::runtime_error("ListViewItem is no longer valid");
        return item;
    }
};

// Connect a legacy `setCallback(eventId, fn)` or Pythonic callback on any widget
static void connectWidgetCallback(WidgetHandle& wh, int eventId, py::object fn)
{
    QWidget* w = wh.check();
    auto cb = std::make_shared<py::object>(std::move(fn));
    WidgetHandle selfHandle(w);

    if (auto* btn = qobject_cast<QAbstractButton*>(w)) {
        if (eventId == GuiEvent::Clicked) {
            QObject::connect(btn, &QAbstractButton::clicked, btn, [cb, selfHandle](bool) {
                py::gil_scoped_acquire gil;
                invokePyCallback(cb, py::make_tuple(selfHandle));
            });
            return;
        }
        if (eventId == GuiEvent::Toggled) {
            QObject::connect(btn, &QAbstractButton::toggled, btn, [cb, selfHandle](bool checked) {
                py::gil_scoped_acquire gil;
                invokePyCallback(cb, py::make_tuple(selfHandle, checked));
            });
            return;
        }
    }
    if (auto* le = qobject_cast<QLineEdit*>(w)) {
        if (eventId == GuiEvent::Changed) {
            QObject::connect(le, &QLineEdit::textChanged, le, [cb, selfHandle](const QString& txt) {
                py::gil_scoped_acquire gil;
                invokePyCallback(cb, py::make_tuple(selfHandle, toStdUtf8(txt)));
            });
            return;
        }
        if (eventId == GuiEvent::Return) {
            QObject::connect(le, &QLineEdit::returnPressed, le, [cb, selfHandle]() {
                py::gil_scoped_acquire gil;
                invokePyCallback(cb, py::make_tuple(selfHandle));
            });
            return;
        }
    }
    if (auto* pte = qobject_cast<QPlainTextEdit*>(w)) {
        if (eventId == GuiEvent::Changed) {
            QObject::connect(pte, &QPlainTextEdit::textChanged, pte, [cb, selfHandle]() {
                py::gil_scoped_acquire gil;
                invokePyCallback(cb, py::make_tuple(selfHandle));
            });
            return;
        }
    }
    if (auto* combo = qobject_cast<QComboBox*>(w)) {
        if (eventId == GuiEvent::Activated) {
            QObject::connect(combo, qOverload<int>(&QComboBox::activated), combo,
                             [cb, selfHandle](int idx) {
                py::gil_scoped_acquire gil;
                invokePyCallback(cb, py::make_tuple(selfHandle, idx + 1));
            });
            return;
        }
        if (eventId == GuiEvent::Changed) {
            QObject::connect(combo, &QComboBox::currentTextChanged, combo,
                             [cb, selfHandle](const QString& txt) {
                py::gil_scoped_acquire gil;
                invokePyCallback(cb, py::make_tuple(selfHandle, toStdUtf8(txt)));
            });
            return;
        }
        if (eventId == GuiEvent::Selection) {
            QObject::connect(combo, qOverload<int>(&QComboBox::currentIndexChanged), combo,
                             [cb, selfHandle](int idx) {
                py::gil_scoped_acquire gil;
                invokePyCallback(cb, py::make_tuple(selfHandle, idx + 1));
            });
            return;
        }
    }
    if (auto* tw = qobject_cast<QTreeWidget*>(w)) {
        if (eventId == GuiEvent::Selection || eventId == GuiEvent::Changed) {
            QObject::connect(tw, &QTreeWidget::itemSelectionChanged, tw, [cb, selfHandle]() {
                py::gil_scoped_acquire gil;
                invokePyCallback(cb, py::make_tuple(selfHandle));
            });
            return;
        }
        if (eventId == GuiEvent::Clicked) {
            QObject::connect(tw, &QTreeWidget::itemClicked, tw, [cb, selfHandle, tw](QTreeWidgetItem* it, int col) {
                py::gil_scoped_acquire gil;
                invokePyCallback(cb, py::make_tuple(selfHandle, ListViewItemHandle(tw, it), col + 1));
            });
            return;
        }
        if (eventId == GuiEvent::DblClicked) {
            QObject::connect(tw, &QTreeWidget::itemDoubleClicked, tw, [cb, selfHandle, tw](QTreeWidgetItem* it, int col) {
                py::gil_scoped_acquire gil;
                invokePyCallback(cb, py::make_tuple(selfHandle, ListViewItemHandle(tw, it), col + 1));
            });
            return;
        }
    }
    if (auto* tab = qobject_cast<QTabWidget*>(w)) {
        if (eventId == GuiEvent::Changed || eventId == GuiEvent::Selection) {
            QObject::connect(tab, &QTabWidget::currentChanged, tab, [cb, selfHandle](int idx) {
                py::gil_scoped_acquire gil;
                invokePyCallback(cb, py::make_tuple(selfHandle, idx + 1));
            });
            return;
        }
    }
    if (auto* menu = qobject_cast<QMenu*>(w)) {
        if (eventId == GuiEvent::Activated || eventId == GuiEvent::Clicked) {
            QObject::connect(menu, &QMenu::triggered, menu, [cb, selfHandle](QAction* act) {
                py::gil_scoped_acquire gil;
                int id = act ? act->property("cara_item_id").toInt() : 0;
                invokePyCallback(cb, py::make_tuple(selfHandle, id));
            });
            return;
        }
    }
}

void initGuiModule(py::module_& m)
{
    // --- gui.event constants ---
    py::module_ ev = m.def_submodule("event", "GUI callback event IDs");
    ev.attr("Clicked") = int(GuiEvent::Clicked);
    ev.attr("Toggled") = int(GuiEvent::Toggled);
    ev.attr("Toggle") = int(GuiEvent::Toggled);
    ev.attr("Changed") = int(GuiEvent::Changed);
    ev.attr("Return") = int(GuiEvent::Return);
    ev.attr("Activated") = int(GuiEvent::Activated);
    ev.attr("Selection") = int(GuiEvent::Selection);
    ev.attr("DblClicked") = int(GuiEvent::DblClicked);
    ev.attr("RightPressed") = int(GuiEvent::RightPressed);
    ev.attr("Closing") = int(GuiEvent::Closing);
    ev.attr("Show") = int(GuiEvent::Show);
    ev.attr("Hide") = int(GuiEvent::Hide);

    // --- ListViewItem ---
    py::class_<ListViewItemHandle> lviCls(m, "ListViewItem");
    defDual(lviCls, "set_text", "setText", [](ListViewItemHandle& h, py::object col1, py::object txt) {
        h.check()->setText(std::max(0, pyToInt(col1) - 1), pyToQString(txt));
    }, py::arg("col"), py::arg("text"));
    defDual(lviCls, "get_text", "getText", [](const ListViewItemHandle& h, int col1) {
        return toStdUtf8(h.check()->text(std::max(0, col1 - 1)));
    }, py::arg("col") = 1);
    defDual(lviCls, "set_selected", "setSelected", [](ListViewItemHandle& h, bool sel) {
        h.check()->setSelected(sel);
    }, py::arg("selected") = true);
    defDual(lviCls, "is_selected", "isSelected", [](const ListViewItemHandle& h) {
        return h.check()->isSelected();
    });
    defDual(lviCls, "set_open", "setOpen", [](ListViewItemHandle& h, bool open) {
        h.check()->setExpanded(open);
    }, py::arg("open") = true);
    defDual(lviCls, "create_item", "createItem", [](ListViewItemHandle& h, py::args texts) {
        auto* child = new QTreeWidgetItem(h.check());
        for (size_t i = 0; i < texts.size(); ++i)
            child->setText(int(i), pyToQString(texts[i]));
        return ListViewItemHandle(h.tree.data(), child);
    });
    defDual(lviCls, "destroy", "remove", [](ListViewItemHandle& h) {
        QTreeWidgetItem* it = h.check();
        delete it;
        h.item = nullptr;
    });

    // --- Unified safe WidgetHandle class exposing methods for all ~15 Qt 6 widgets ---
    py::class_<WidgetHandle> wCls(m, "Widget");

    // Universal QWidget methods
    defDual(wCls, "widget_ptr", "widgetPtr", &WidgetHandle::rawPtr);
    defDual(wCls, "is_valid", "isValid", &WidgetHandle::isValid);
    wCls.def("show", [](WidgetHandle& h) { h.check()->show(); });
    wCls.def("hide", [](WidgetHandle& h) { h.check()->hide(); });
    wCls.def("close", [](WidgetHandle& h) { return h.check()->close(); });
    wCls.def("destroy", [](WidgetHandle& h, bool /*deferred*/) {
        if (!h.ptr.isNull()) {
            QWidget* w = h.ptr.data();
            QWidget* p = w->parentWidget();
            if (p && p->layout()) {
                p->layout()->removeWidget(w);
                if (auto* gl = qobject_cast<QGridLayout*>(p->layout())) {
                    if (gl->count() == 0)
                        p->setProperty("cara_grid_count", 0);
                }
            }
            w->hide();
            w->setParent(nullptr);
            w->deleteLater();
        }
    }, py::arg("deferred") = true);
    wCls.def("resize", [](WidgetHandle& h, py::object w, py::object hh) {
        h.check()->resize(pyToInt(w), pyToInt(hh));
    }, py::arg("w"), py::arg("h"));
    wCls.def("move", [](WidgetHandle& h, py::object x, py::object y) {
        h.check()->move(pyToInt(x), pyToInt(y));
    }, py::arg("x"), py::arg("y"));
    defDual(wCls, "get_size", "getSize", [](const WidgetHandle& h) {
        QSize sz = h.check()->size();
        return py::make_tuple(sz.width(), sz.height());
    });
    defDual(wCls, "set_minimum_size", "setMinimumSize", [](WidgetHandle& h, py::object w, py::object hh) {
        h.check()->setMinimumSize(pyToInt(w), pyToInt(hh));
    }, py::arg("w"), py::arg("h"));
    defDual(wCls, "set_maximum_size", "setMaximumSize", [](WidgetHandle& h, py::object w, py::object hh) {
        h.check()->setMaximumSize(pyToInt(w), pyToInt(hh));
    }, py::arg("w"), py::arg("h"));
    defDual(wCls, "set_caption", "setCaption", [](WidgetHandle& h, py::object t) {
        h.check()->setWindowTitle(pyToQString(t));
    }, py::arg("title"));
    defDual(wCls, "get_caption", "getCaption", [](const WidgetHandle& h) {
        return toStdUtf8(h.check()->windowTitle());
    });
    defDual(wCls, "set_enabled", "setEnabled", [](WidgetHandle& h, bool on) {
        h.check()->setEnabled(on);
    }, py::arg("enabled") = true);
    defDual(wCls, "is_enabled", "isEnabled", [](const WidgetHandle& h) { return h.check()->isEnabled(); });
    defDual(wCls, "is_visible", "isVisible", [](const WidgetHandle& h) { return h.check()->isVisible(); });
    defDual(wCls, "set_bg_color", "setBgColor", [](WidgetHandle& h, py::object c) {
        QWidget* w = h.check();
        QColor clr(pyToQString(c));
        w->setAutoFillBackground(true);
        QPalette pal = w->palette();
        pal.setColor(QPalette::Window, clr);
        pal.setColor(QPalette::Base, clr);
        w->setPalette(pal);
    }, py::arg("color"));
    defDual(wCls, "update_all", "updateAll", [](WidgetHandle& h) { h.check()->update(); });
    defDual(wCls, "set_callback", "setCallback", &connectWidgetCallback, py::arg("event"), py::arg("callback"));
    defDual(wCls, "on_click", "onClick", [](WidgetHandle& h, py::object fn) {
        connectWidgetCallback(h, GuiEvent::Clicked, std::move(fn));
    }, py::arg("callback"));
    defDual(wCls, "on_change", "onChange", [](WidgetHandle& h, py::object fn) {
        connectWidgetCallback(h, GuiEvent::Changed, std::move(fn));
    }, py::arg("callback"));
    defDual(wCls, "get_parent_widget", "getParentWidget", [](const WidgetHandle& h) -> py::object {
        QWidget* p = h.check()->parentWidget();
        return p ? py::cast(WidgetHandle(p)) : py::none();
    });
    defDual(wCls, "get_top_level_widget", "getTopLevelWidget", [](const WidgetHandle& h) -> py::object {
        QWidget* p = h.check()->window();
        return p ? py::cast(WidgetHandle(p)) : py::none();
    });
    defDual(wCls, "get_data", "getData", [](const WidgetHandle& h) -> py::object {
        QWidget* w = h.check();
        auto& store = widgetDataStore();
        auto it = store.find(w);
        if (it != store.end())
            return it->second;
        py::object tbl;
        try {
            tbl = py::module_::import("cara_lua2py.compat").attr("Table")();
        } catch (...) {
            tbl = py::dict();
        }
        store[w] = tbl;
        QObject::connect(w, &QObject::destroyed, [w]() {
            if (!Py_IsInitialized())
                return;
            py::gil_scoped_acquire gil;
            widgetDataStore().erase(w);
        });
        return tbl;
    });

    // Layout container methods (HBox, VBox, Grid, GroupBox)
    defDual(wCls, "set_margin", "setMargin", [](WidgetHandle& h, py::object mVal) {
        int mv = pyToInt(mVal);
        if (QLayout* lay = h.check()->layout())
            lay->setContentsMargins(mv, mv, mv, mv);
    }, py::arg("margin"));
    defDual(wCls, "set_spacing", "setSpacing", [](WidgetHandle& h, py::object sp) {
        if (QLayout* lay = h.check()->layout())
            lay->setSpacing(pyToInt(sp));
    }, py::arg("spacing"));
    defDual(wCls, "set_title", "setTitle", [](WidgetHandle& h, py::object t) {
        QString qt = pyToQString(t);
        if (auto* gb = qobject_cast<QGroupBox*>(h.check()))
            gb->setTitle(qt);
        else
            h.check()->setWindowTitle(qt);
    }, py::arg("title"));
    defDual(wCls, "set_central_widget", "setCentralWidget", [](WidgetHandle& h, WidgetHandle child) {
        QWidget* w = h.check();
        QWidget* c = child.check();
        if (auto* mw = qobject_cast<QMainWindow*>(w)) {
            mw->setCentralWidget(c);
        } else if (auto* dlg = qobject_cast<QDialog*>(w)) {
            if (!dlg->layout()) new QVBoxLayout(dlg);
            dlg->layout()->addWidget(c);
        } else if (auto* sa = qobject_cast<QScrollArea*>(w)) {
            sa->setWidget(c);
        } else {
            addToParentLayout(w, c);
        }
    }, py::arg("widget"));

    // Dialog methods
    wCls.def("exec", [](WidgetHandle& h) { return h.checkAs<QDialog>("Dialog")->exec() == QDialog::Accepted; });
    wCls.def("accept", [](WidgetHandle& h) { h.checkAs<QDialog>("Dialog")->accept(); });
    wCls.def("reject", [](WidgetHandle& h) { h.checkAs<QDialog>("Dialog")->reject(); });
    defDual(wCls, "set_modal", "setModal", [](WidgetHandle& h, bool modal) {
        h.checkAs<QDialog>("Dialog")->setModal(modal);
    }, py::arg("modal") = true);

    // Label / Button / LineEdit / MultiLineEdit / TextView text methods
    defDual(wCls, "set_text", "setText", [](WidgetHandle& h, py::object txt) {
        QWidget* w = h.check();
        QString qt = pyToQString(txt);
        if (auto* lbl = qobject_cast<QLabel*>(w)) lbl->setText(qt);
        else if (auto* btn = qobject_cast<QAbstractButton*>(w)) btn->setText(qt);
        else if (auto* le = qobject_cast<QLineEdit*>(w)) le->setText(qt);
        else if (auto* pte = qobject_cast<QPlainTextEdit*>(w)) pte->setPlainText(qt);
        else if (auto* te = qobject_cast<QTextEdit*>(w)) te->setText(qt);
        else throw std::runtime_error("Widget does not support set_text()");
    }, py::arg("text") = py::str(""));
    defDual(wCls, "get_text", "getText", [](const WidgetHandle& h) {
        QWidget* w = h.check();
        if (auto* lbl = qobject_cast<QLabel*>(w)) return toStdUtf8(lbl->text());
        if (auto* btn = qobject_cast<QAbstractButton*>(w)) return toStdUtf8(btn->text());
        if (auto* le = qobject_cast<QLineEdit*>(w)) return toStdUtf8(le->text());
        if (auto* pte = qobject_cast<QPlainTextEdit*>(w)) return toStdUtf8(pte->toPlainText());
        if (auto* te = qobject_cast<QTextEdit*>(w)) return toStdUtf8(te->toPlainText());
        if (auto* cb = qobject_cast<QComboBox*>(w)) return toStdUtf8(cb->currentText());
        throw std::runtime_error("Widget does not support get_text()");
    });
    defDual(wCls, "set_read_only", "setReadOnly", [](WidgetHandle& h, bool ro) {
        QWidget* w = h.check();
        if (auto* le = qobject_cast<QLineEdit*>(w)) le->setReadOnly(ro);
        else if (auto* pte = qobject_cast<QPlainTextEdit*>(w)) pte->setReadOnly(ro);
        else if (auto* te = qobject_cast<QTextEdit*>(w)) te->setReadOnly(ro);
    }, py::arg("read_only") = true);

    // Button / CheckBox / RadioButton methods
    defDual(wCls, "is_checked", "isChecked", [](const WidgetHandle& h) {
        return h.checkAs<QAbstractButton>("Button")->isChecked();
    });
    defDual(wCls, "is_on", "isOn", [](const WidgetHandle& h) {
        return h.checkAs<QAbstractButton>("Button")->isChecked();
    });
    defDual(wCls, "set_checked", "setChecked", [](WidgetHandle& h, bool on) {
        h.checkAs<QAbstractButton>("Button")->setChecked(on);
    }, py::arg("checked") = true);
    defDual(wCls, "set_on", "setOn", [](WidgetHandle& h, bool on) {
        h.checkAs<QAbstractButton>("Button")->setChecked(on);
    }, py::arg("on") = true);
    defDual(wCls, "set_default", "setDefault", [](WidgetHandle& h, bool on) {
        h.checkAs<QPushButton>("PushButton")->setDefault(on);
    }, py::arg("default") = true);
    defDual(wCls, "set_flat", "setFlat", [](WidgetHandle& h, bool on) {
        h.checkAs<QPushButton>("PushButton")->setFlat(on);
    }, py::arg("flat") = true);
    defDual(wCls, "set_toggle_button", "setToggleButton", [](WidgetHandle& h, bool on) {
        h.checkAs<QAbstractButton>("Button")->setCheckable(on);
    }, py::arg("checkable") = true);

    // ComboBox methods
    defDual(wCls, "add_item", "addItem", [](WidgetHandle& h, py::object txt) {
        auto* cb = h.checkAs<QComboBox>("ComboBox");
        cb->addItem(pyToQString(txt));
        return cb->count();
    }, py::arg("text"));
    defDual(wCls, "set_current_item", "setCurrentItem", [](WidgetHandle& h, py::object idxObj) {
        int idx0 = idxObj.is_none() ? -1 : (pyToInt(idxObj) - 1);
        if (auto* cb = qobject_cast<QComboBox*>(h.check()))
            cb->setCurrentIndex(idx0);
        else if (auto* tab = qobject_cast<QTabWidget*>(h.check()))
            tab->setCurrentIndex(idx0);
        else if (auto* sw = qobject_cast<QStackedWidget*>(h.check()))
            sw->setCurrentIndex(idx0);
    }, py::arg("index"));
    defDual(wCls, "get_current_item", "getCurrentItem", [](const WidgetHandle& h) -> py::object {
        if (auto* cb = qobject_cast<QComboBox*>(h.check()))
            return py::int_(cb->currentIndex() + 1);
        if (auto* tw = qobject_cast<QTreeWidget*>(h.check())) {
            QTreeWidgetItem* it = tw->currentItem();
            return it ? py::cast(ListViewItemHandle(tw, it)) : py::none();
        }
        if (auto* tab = qobject_cast<QTabWidget*>(h.check()))
            return py::int_(tab->currentIndex() + 1);
        return py::none();
    });
    defDual(wCls, "get_current_text", "getCurrentText", [](const WidgetHandle& h) {
        return toStdUtf8(h.checkAs<QComboBox>("ComboBox")->currentText());
    });
    defDual(wCls, "set_editable", "setEditable", [](WidgetHandle& h, bool on) {
        h.checkAs<QComboBox>("ComboBox")->setEditable(on);
    }, py::arg("editable") = true);
    defDual(wCls, "set_edit_text", "setEditText", [](WidgetHandle& h, py::object txt) {
        h.checkAs<QComboBox>("ComboBox")->setEditText(pyToQString(txt));
    }, py::arg("text"));
    defDual(wCls, "get_item_count", "count", [](const WidgetHandle& h) {
        if (auto* cb = qobject_cast<QComboBox*>(h.check()))
            return cb->count();
        if (auto* tw = qobject_cast<QTreeWidget*>(h.check()))
            return tw->topLevelItemCount();
        return 0;
    });
    defDual(wCls, "clear", "clear", [](WidgetHandle& h) {
        QWidget* w = h.check();
        if (auto* cb = qobject_cast<QComboBox*>(w)) cb->clear();
        else if (auto* tw = qobject_cast<QTreeWidget*>(w)) tw->clear();
        else if (auto* le = qobject_cast<QLineEdit*>(w)) le->clear();
        else if (auto* pte = qobject_cast<QPlainTextEdit*>(w)) pte->clear();
        else if (auto* te = qobject_cast<QTextEdit*>(w)) te->clear();
    });

    // TabWidget methods
    defDual(wCls, "add_tab", "addTab", [](WidgetHandle& h, WidgetHandle page, const std::string& label) {
        h.checkAs<QTabWidget>("TabWidget")->addTab(page.check(), toQString(label));
    }, py::arg("widget"), py::arg("label"));
    defDual(wCls, "show_page", "showPage", [](WidgetHandle& h, WidgetHandle page) {
        if (auto* tab = qobject_cast<QTabWidget*>(h.check()))
            tab->setCurrentWidget(page.check());
        else if (auto* sw = qobject_cast<QStackedWidget*>(h.check()))
            sw->setCurrentWidget(page.check());
    }, py::arg("widget"));

    // ListView (QTreeWidget) methods
    defDual(wCls, "add_column", "addColumn", [](WidgetHandle& h, const std::string& label) {
        auto* tw = h.checkAs<QTreeWidget>("ListView");
        int c = tw->columnCount();
        // Initial QTreeWidget has columnCount==1 with empty header "1"
        if (c == 1 && !tw->property("cara_cols_init").toBool()) {
            tw->setHeaderLabels(QStringList() << toQString(label));
            tw->setProperty("cara_cols_init", true);
            return 1;
        }
        QStringList hdrs;
        for (int i = 0; i < c; ++i)
            hdrs << tw->headerItem()->text(i);
        hdrs << toQString(label);
        tw->setColumnCount(hdrs.size());
        tw->setHeaderLabels(hdrs);
        return int(hdrs.size());
    }, py::arg("label"));
    defDual(wCls, "create_item", "createItem", [](WidgetHandle& h, py::args texts) {
        auto* tw = h.checkAs<QTreeWidget>("ListView");
        auto* it = new QTreeWidgetItem(tw);
        for (size_t i = 0; i < texts.size(); ++i)
            it->setText(int(i), pyToQString(texts[i]));
        return ListViewItemHandle(tw, it);
    });
    defDual(wCls, "set_multi_selection", "setMultiSelection", [](WidgetHandle& h, bool multi) {
        h.checkAs<QTreeWidget>("ListView")->setSelectionMode(
            multi ? QAbstractItemView::ExtendedSelection : QAbstractItemView::SingleSelection);
    }, py::arg("multi") = true);
    defDual(wCls, "get_selected_items", "getSelectedItems", [](const WidgetHandle& h) {
        auto* tw = h.checkAs<QTreeWidget>("ListView");
        py::list out;
        for (QTreeWidgetItem* it : tw->selectedItems())
            out.append(py::cast(ListViewItemHandle(tw, it)));
        return out;
    });
    defDual(wCls, "get_first_child", "getFirstChild", [](const WidgetHandle& h) -> py::object {
        auto* tw = h.checkAs<QTreeWidget>("ListView");
        QTreeWidgetItem* it = tw->topLevelItem(0);
        return it ? py::cast(ListViewItemHandle(tw, it)) : py::none();
    });

    // MenuBar & PopupMenu (QMenu) methods (used by cara.explorer!)
    defDual(wCls, "insert_item", "insertItem",
            [](WidgetHandle& h, const std::string& text, py::object cbOrId, py::object accelObj) {
        auto* menu = h.checkAs<QMenu>("PopupMenu");
        int nextId = menu->property("cara_next_id").toInt() + 1;
        menu->setProperty("cara_next_id", nextId);
        QAction* act = menu->addAction(toQString(text));
        int itemId = nextId;
        if (py::isinstance<py::int_>(cbOrId)) {
            itemId = cbOrId.cast<int>();
        } else if (!cbOrId.is_none() && PyCallable_Check(cbOrId.ptr())) {
            auto cb = std::make_shared<py::object>(cbOrId);
            WidgetHandle selfHandle(menu);
            QObject::connect(act, &QAction::triggered, menu, [cb, selfHandle, itemId]() {
                py::gil_scoped_acquire gil;
                invokePyCallback(cb, py::make_tuple(selfHandle, itemId));
            });
        }
        if (!accelObj.is_none())
            act->setShortcut(QKeySequence(pyToQString(accelObj)));
        act->setProperty("cara_item_id", itemId);
        return itemId;
    }, py::arg("text"), py::arg("callback_or_id") = py::none(), py::arg("accel") = py::none());

    defDual(wCls, "insert_separator", "insertSeparator", [](WidgetHandle& h) {
        h.checkAs<QMenu>("PopupMenu")->addSeparator();
    });
    defDual(wCls, "insert_submenu", "insertSubmenu",
            [](WidgetHandle& h, WidgetHandle sub, const std::string& text) {
        QWidget* w = h.check();
        auto* subMenu = sub.checkAs<QMenu>("PopupMenu");
        subMenu->setTitle(toQString(text));
        if (auto* mb = qobject_cast<QMenuBar*>(w)) {
            mb->addMenu(subMenu);
        } else if (auto* menu = qobject_cast<QMenu*>(w)) {
            menu->addMenu(subMenu);
        } else {
            throw std::runtime_error("insert_submenu requires a MenuBar or PopupMenu");
        }
    }, py::arg("submenu"), py::arg("text"));
    defDual(wCls, "remove_item", "removeItem", [](WidgetHandle& h, int itemId) {
        auto* menu = h.checkAs<QMenu>("PopupMenu");
        for (QAction* act : menu->actions()) {
            if (act->property("cara_item_id").toInt() == itemId) {
                menu->removeAction(act);
                delete act;
                return;
            }
        }
    }, py::arg("item_id"));
    defDual(wCls, "get_menu_bar", "getMenuBar", [](const WidgetHandle& h) {
        return WidgetHandle(h.checkAs<QMainWindow>("MainWindow")->menuBar());
    });

    // Qt GUI introspection, automation, and screenshot capture (for headless testing & scripting)
    defDual(wCls, "class_name", "className", [](const WidgetHandle& h) {
        return std::string(h.check()->metaObject()->className());
    });
    defDual(wCls, "object_name", "objectName", [](const WidgetHandle& h) {
        return toStdUtf8(h.check()->objectName());
    });
    defDual(wCls, "size", "getSize", [](const WidgetHandle& h) {
        QWidget* w = h.check();
        return py::make_tuple(w->width(), w->height());
    });
    defDual(wCls, "find_children", "findChildren", [](const WidgetHandle& h) {
        QWidget* w = h.check();
        py::list out;
        for (QWidget* ch : w->findChildren<QWidget*>())
            out.append(py::cast(WidgetHandle(ch)));
        return out;
    });
    wCls.def("click", [](WidgetHandle& h) {
        h.checkAs<QAbstractButton>("Button")->click();
    });
    defDual(wCls, "activate_item", "activateItem", [](WidgetHandle& h, py::object idxObj) {
        auto* cb = h.checkAs<QComboBox>("ComboBox");
        int idx0 = pyToInt(idxObj) - 1;
        if (idx0 >= 0 && idx0 < cb->count()) {
            cb->setCurrentIndex(idx0);
            Q_EMIT cb->activated(idx0);
        }
    }, py::arg("index"));
    defDual(wCls, "get_item_text", "getItemText", [](const WidgetHandle& h, py::object idxObj) {
        auto* cb = h.checkAs<QComboBox>("ComboBox");
        int idx0 = pyToInt(idxObj) - 1;
        return toStdUtf8(cb->itemText(idx0));
    }, py::arg("index"));
    wCls.def("grab", [](const WidgetHandle& h, const std::string& path) {
        QWidget* w = h.check();
        if (w->width() <= 0 || w->height() <= 0)
            w->adjustSize();
        QPixmap pm = w->grab();
        return pm.save(toQString(path));
    }, py::arg("path"));

    // --- Widget factories (matching legacy gui.create* + snake_case) ---
    defDual(m, "create_widget", "createWidget", [](py::object parent) {
        QWidget* p = parentPtr(parent);
        auto* w = new QWidget(p);
        addToParentLayout(p, w);
        return WidgetHandle(w);
    }, py::arg("parent") = py::none());

    defDual(m, "create_dialog", "createDialog", [](py::object parent) {
        auto* d = new QDialog(parentPtr(parent));
        return WidgetHandle(d);
    }, py::arg("parent") = py::none());

    defDual(m, "create_main_window", "createMainWindow", [](py::object parent) {
        auto* mw = new QMainWindow(parentPtr(parent));
        mw->setAttribute(Qt::WA_DeleteOnClose);
        return WidgetHandle(mw);
    }, py::arg("parent") = py::none());

    defDual(m, "create_hbox", "createHBox", [](py::object parent) {
        QWidget* p = parentPtr(parent);
        auto* f = new QFrame(p);
        auto* lay = new QHBoxLayout(f);
        lay->setContentsMargins(2, 2, 2, 2);
        addToParentLayout(p, f);
        return WidgetHandle(f);
    }, py::arg("parent") = py::none());

    defDual(m, "create_vbox", "createVBox", [](py::object parent) {
        QWidget* p = parentPtr(parent);
        auto* f = new QFrame(p);
        auto* lay = new QVBoxLayout(f);
        lay->setContentsMargins(2, 2, 2, 2);
        addToParentLayout(p, f);
        return WidgetHandle(f);
    }, py::arg("parent") = py::none());

    defDual(m, "create_grid", "createGrid", [](py::object parent, py::object nObj, bool vertical) {
        QWidget* p = parentPtr(parent);
        int n = nObj.is_none() ? 2 : std::max(1, pyToInt(nObj));
        auto* f = new QFrame(p);
        auto* lay = new QGridLayout(f);
        lay->setContentsMargins(2, 2, 2, 2);
        f->setProperty("cara_grid_n", n);
        f->setProperty("cara_grid_vertical", vertical);
        f->setProperty("cara_grid_count", 0);
        if (!p) f->setAttribute(Qt::WA_DeleteOnClose);
        addToParentLayout(p, f);
        return WidgetHandle(f);
    }, py::arg("parent") = py::none(), py::arg("cols") = 2, py::arg("vertical") = false);

    defDual(m, "create_group_box", "createGroupBox", [](py::object parent, py::object title, py::object colsObj) {
        QWidget* p = parentPtr(parent);
        int cols = colsObj.is_none() ? 1 : std::max(1, pyToInt(colsObj));
        auto* gb = new QGroupBox(pyToQString(title), p);
        if (cols > 1) {
            new QGridLayout(gb);
            gb->setProperty("cara_grid_n", cols);
            gb->setProperty("cara_grid_vertical", false);
            gb->setProperty("cara_grid_count", 0);
        } else {
            new QVBoxLayout(gb);
        }
        addToParentLayout(p, gb);
        return WidgetHandle(gb);
    }, py::arg("parent") = py::none(), py::arg("title") = py::str(""), py::arg("cols") = 1);

    defDual(m, "create_button_group", "createButtonGroup", [](py::object parent, py::object title, py::object colsObj) {
        QWidget* p = parentPtr(parent);
        int cols = colsObj.is_none() ? 1 : std::max(1, pyToInt(colsObj));
        auto* gb = new QGroupBox(pyToQString(title), p);
        if (cols > 1) {
            new QGridLayout(gb);
            gb->setProperty("cara_grid_n", cols);
            gb->setProperty("cara_grid_vertical", false);
            gb->setProperty("cara_grid_count", 0);
        } else {
            new QVBoxLayout(gb);
        }
        addToParentLayout(p, gb);
        return WidgetHandle(gb);
    }, py::arg("parent") = py::none(), py::arg("title") = py::str(""), py::arg("cols") = 1);

    defDual(m, "create_frame", "createFrame", [](py::object parent) {
        QWidget* p = parentPtr(parent);
        auto* f = new QFrame(p);
        f->setFrameStyle(QFrame::StyledPanel | QFrame::Plain);
        addToParentLayout(p, f);
        return WidgetHandle(f);
    }, py::arg("parent") = py::none());

    defDual(m, "create_label", "createLabel", [](py::object parent, py::object text) {
        QWidget* p = parentPtr(parent);
        auto* lbl = new QLabel(pyToQString(text), p);
        addToParentLayout(p, lbl);
        return WidgetHandle(lbl);
    }, py::arg("parent") = py::none(), py::arg("text") = py::str(""));

    defDual(m, "create_line_edit", "createLineEdit", [](py::object parent, py::object text) {
        QWidget* p = parentPtr(parent);
        auto* le = new QLineEdit(pyToQString(text), p);
        addToParentLayout(p, le);
        return WidgetHandle(le);
    }, py::arg("parent") = py::none(), py::arg("text") = py::str(""));

    defDual(m, "create_multi_line_edit", "createMultiLineEdit", [](py::object parent, py::object text) {
        QWidget* p = parentPtr(parent);
        auto* te = new QPlainTextEdit(pyToQString(text), p);
        addToParentLayout(p, te);
        return WidgetHandle(te);
    }, py::arg("parent") = py::none(), py::arg("text") = py::str(""));

    defDual(m, "create_text_view", "createTextView", [](py::object parent, py::object text) {
        QWidget* p = parentPtr(parent);
        auto* tv = new QTextEdit(p);
        tv->setReadOnly(true);
        QString qt = pyToQString(text);
        if (!qt.isEmpty()) tv->setText(qt);
        addToParentLayout(p, tv);
        return WidgetHandle(tv);
    }, py::arg("parent") = py::none(), py::arg("text") = py::str(""));

    defDual(m, "create_push_button", "createPushButton", [](py::object parent, py::object text) {
        QWidget* p = parentPtr(parent);
        auto* btn = new QPushButton(pyToQString(text), p);
        addToParentLayout(p, btn);
        return WidgetHandle(btn);
    }, py::arg("parent") = py::none(), py::arg("text") = py::str(""));

    defDual(m, "create_check_box", "createCheckBox", [](py::object parent, py::object text) {
        QWidget* p = parentPtr(parent);
        auto* cb = new QCheckBox(pyToQString(text), p);
        addToParentLayout(p, cb);
        return WidgetHandle(cb);
    }, py::arg("parent") = py::none(), py::arg("text") = py::str(""));

    defDual(m, "create_radio_button", "createRadioButton", [](py::object parent, py::object text) {
        QWidget* p = parentPtr(parent);
        auto* rb = new QRadioButton(pyToQString(text), p);
        rb->setAutoExclusive(false);
        addToParentLayout(p, rb);
        return WidgetHandle(rb);
    }, py::arg("parent") = py::none(), py::arg("text") = py::str(""));

    defDual(m, "create_combo_box", "createComboBox", [](py::object parent) {
        QWidget* p = parentPtr(parent);
        auto* cb = new QComboBox(p);
        addToParentLayout(p, cb);
        return WidgetHandle(cb);
    }, py::arg("parent") = py::none());

    defDual(m, "create_list_view", "createListView", [](py::object parent) {
        QWidget* p = parentPtr(parent);
        auto* tw = new QTreeWidget(p);
        tw->setRootIsDecorated(false);
        tw->setAllColumnsShowFocus(true);
        addToParentLayout(p, tw);
        return WidgetHandle(tw);
    }, py::arg("parent") = py::none());

    defDual(m, "create_tab_widget", "createTabWidget", [](py::object parent) {
        QWidget* p = parentPtr(parent);
        auto* tab = new QTabWidget(p);
        addToParentLayout(p, tab);
        return WidgetHandle(tab);
    }, py::arg("parent") = py::none());

    defDual(m, "create_scroll_view", "createScrollView", [](py::object parent) {
        QWidget* p = parentPtr(parent);
        auto* sa = new QScrollArea(p);
        sa->setWidgetResizable(true);
        addToParentLayout(p, sa);
        return WidgetHandle(sa);
    }, py::arg("parent") = py::none());

    defDual(m, "create_widget_stack", "createWidgetStack", [](py::object parent) {
        QWidget* p = parentPtr(parent);
        auto* sw = new QStackedWidget(p);
        addToParentLayout(p, sw);
        return WidgetHandle(sw);
    }, py::arg("parent") = py::none());

    defDual(m, "create_splitter", "createSplitter", [](py::object parent, bool vertical) {
        QWidget* p = parentPtr(parent);
        auto* sp = new QSplitter(vertical ? Qt::Vertical : Qt::Horizontal, p);
        addToParentLayout(p, sp);
        return WidgetHandle(sp);
    }, py::arg("parent") = py::none(), py::arg("vertical") = false);

    defDual(m, "create_popup_menu", "createPopupMenu", [](py::object parent) {
        auto* menu = new QMenu(parentPtr(parent));
        return WidgetHandle(menu);
    }, py::arg("parent") = py::none());

    defDual(m, "get_cursor_pos", "getCursorPos", []() {
        QPoint pt = QCursor::pos();
        return py::make_tuple(pt.x(), pt.y());
    });

    defDual(m, "top_level_widgets", "topLevelWidgets", []() {
        py::list out;
        for (QWidget* w : QApplication::topLevelWidgets())
            out.append(py::cast(WidgetHandle(w)));
        return out;
    });

    defDual(m, "active_modal_widget", "activeModalWidget", []() -> py::object {
        QWidget* w = QApplication::activeModalWidget();
        return w ? py::cast(WidgetHandle(w)) : py::none();
    });

    defDual(m, "process_events", "processEvents", []() {
        QApplication::processEvents();
    });

    defDual(m, "close_all_windows", "closeAllWindows", []() {
        QApplication::closeAllWindows();
        QApplication::processEvents();
    });

    defDual(m, "get_callback_errors", "getCallbackErrors", []() {
        py::module_ boot = py::module_::import("_cara_bootstrap");
        return py::list(boot.attr("callback_errors"));
    });

    defDual(m, "clear_callback_errors", "clearCallbackErrors", []() {
        py::module_ boot = py::module_::import("_cara_bootstrap");
        boot.attr("callback_errors").attr("clear")();
    });
}

} // namespace Py
