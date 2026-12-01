/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * Native C++ spectrum plotting & vector SVG export for Python scripts (cara.plot).
 */

#include <PyQt/PyPlot.h>
#include <PyScript/PyModules.h>

#include <Lexi/Canvas.h>
#include <Lexi/Allocation.h>
#include <Lexi/Requisition.h>
#include <SpecView/ViewAreaMdl.h>
#include <Root/Application.h>
#include <Gui/FileDialog.h>

#include <QFileDialog>
#include <QFileInfo>
#include <QImage>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPaintEvent>
#include <QPrintDialog>
#include <QPrinter>
#include <QScrollArea>
#include <QSvgGenerator>

#include <stdexcept>

namespace Py
{
using namespace Spec;
using namespace Lexi;

static constexpr double s_twipPerPt = 20.0;

static inline double ppmToPoint(PPM p, const PpmRange& r, double x, double w)
{
    return x + (p - r.first) * (w / r.getWidth()) * r.getSign();
}

static inline double pointToPpm(double x, const PpmRange& r, double o, double w)
{
    return r.first + PPM(x - o) / ((w / r.getWidth()) * r.getSign());
}

// --- ContourPlotObj ---

ContourPlotObj::ContourPlotObj()
{
    d_vp = std::shared_ptr<Viewport>(new Viewport(nullptr), [](Viewport* p) { if (p) p->deleteLater(); });
    Root::Ref<ViewAreaMdl> mdl = new ViewAreaMdl(true, true, true, true);
    d_viewer = new SpecViewer(mdl);
    d_buf = new SpecBufferMdl(mdl);
    d_cv = new ContourView(d_buf, false);
    d_viewer->getViews()->append(d_cv);
    d_cv->createLevelsMin(1.4f, 400, ContourView::Both);
}

ContourPlotObj::ContourPlotObj(const Buffer& buf)
    : ContourPlotObj()
{
    setBuffer(buf);
}

void ContourPlotObj::setBuffer(const Buffer& buf)
{
    if (buf.getDimCount() != 2)
        throw std::invalid_argument("Buffer must have two dimensions");
    d_buf->setBuffer(buf);
}

void ContourPlotObj::setPosColor(const QString& color)
{
    d_cv->setPosColor(QColor(color));
}

void ContourPlotObj::setNegColor(const QString& color)
{
    d_cv->setNegColor(QColor(color));
}

void ContourPlotObj::setLineWidth(double pt)
{
    d_cv->setWidth(static_cast<Twips>(pt * s_twipPerPt));
}

void ContourPlotObj::setParams(double factor, double threshold, const QString& option)
{
    ContourView::Option o = ContourView::Both;
    if (option == "+")
        o = ContourView::Positive;
    else if (option == "-")
        o = ContourView::Negative;
    else if (!option.isEmpty() && option != "+-" && option != "both")
        throw std::invalid_argument("Invalid contour option: " + toStdUtf8(option));
    d_cv->createLevelsMin(static_cast<float>(factor), static_cast<Amplitude>(threshold), o);
}

double ContourPlotObj::toPoint(int dim1, double orig, double width, double ppm) const
{
    int d = dim1 - 1;
    if (d != 0 && d != 1)
        throw std::out_of_range("Dimension must be 1 or 2");
    return ppmToPoint(static_cast<PPM>(ppm), d_buf->getBuffer().getScale(d).getRange(), orig, width);
}

double ContourPlotObj::toPpm(int dim1, double orig, double width, double x) const
{
    int d = dim1 - 1;
    if (d != 0 && d != 1)
        throw std::out_of_range("Dimension must be 1 or 2");
    return pointToPpm(x, d_buf->getBuffer().getScale(d).getRange(), orig, width);
}

// --- SlicePlotObj ---

SlicePlotObj::SlicePlotObj(int dim1)
{
    int dim = dim1 - 1;
    if (dim != 0 && dim != 1)
        throw std::out_of_range("Slice dimension must be 1 or 2");
    d_vp = std::shared_ptr<Viewport>(new Viewport(nullptr), [](Viewport* p) { if (p) p->deleteLater(); });
    Root::Ref<ViewAreaMdl> mdl = new ViewAreaMdl(dim == DimX, dim == DimY, dim == DimX, dim == DimY);
    d_viewer = new SpecViewer(mdl);
    d_buf = new SpecBufferMdl(mdl);
    d_sv = new SliceView(d_buf);
    d_viewer->getViews()->append(d_sv);
}

SlicePlotObj::SlicePlotObj(int dim1, const Buffer& buf)
    : SlicePlotObj(dim1)
{
    setBuffer(buf);
}

void SlicePlotObj::setBuffer(const Buffer& buf)
{
    if (buf.getDimCount() != 1)
        throw std::invalid_argument("Buffer must have one dimension");
    d_buf->setBuffer(buf);
}

int SlicePlotObj::getDimension() const
{
    return int(d_viewer->getViewArea()->getDim()) + 1;
}

void SlicePlotObj::setColor(const QString& color)
{
    d_sv->setColor(QColor(color));
}

std::pair<double, double> SlicePlotObj::getMinMax() const
{
    return { double(d_sv->getMin()), double(d_sv->getMax()) };
}

void SlicePlotObj::setMinMax(double mn, double mx)
{
    d_sv->setMinMax(static_cast<Amplitude>(mn), static_cast<Amplitude>(mx));
}

void SlicePlotObj::recalcMinMax()
{
    d_sv->recalcMinMax();
}

void SlicePlotObj::setAutoScale(bool on, bool symmetric)
{
    d_sv->setAutoScale(on, symmetric);
}

double SlicePlotObj::toPoint(double orig, double width, double ppm) const
{
    return ppmToPoint(static_cast<PPM>(ppm), d_buf->getBuffer().getScale(DimX).getRange(), orig, width);
}

double SlicePlotObj::toPpm(double orig, double width, double x) const
{
    return pointToPpm(x, d_buf->getBuffer().getScale(DimX).getRange(), orig, width);
}

// --- CanvasView & CanvasWindow ---

CanvasView::CanvasView(QWidget* parent)
    : QWidget(parent)
{
    setAutoFillBackground(true);
    QPalette pal = palette();
    pal.setColor(QPalette::Window, Qt::white);
    setPalette(pal);
    setMinimumSize(600, 400);
}

void CanvasView::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    if (!d_p.isActive() && !d_pic.isNull())
        painter.drawPicture(QPoint(0, 0), d_pic);
}

CanvasWindow::CanvasWindow(bool showWindow, QWidget* parent)
    : QMainWindow(parent)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle("CARA - Python Canvas");

    d_view = new CanvasView(this);
    d_view->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Minimum);
    QScrollArea* sa = new QScrollArea(this);
    sa->setWidget(d_view);
    sa->setWidgetResizable(true);
    setCentralWidget(sa);

    QMenu* menu = menuBar()->addMenu("&File");
    menu->addAction("&Open...", QKeySequence(tr("Ctrl+O")), this, &CanvasWindow::handleLoad);
    menu->addAction("&Save Picture...", QKeySequence(tr("Ctrl+S")), this, &CanvasWindow::handleSave);
    menu->addAction("Export &SVG...", this, &CanvasWindow::handleSaveSvg);
    menu->addSeparator();
    menu->addAction("&Print...", QKeySequence(tr("Ctrl+P")), this, &CanvasWindow::handlePrint);
    menu->addSeparator();
    menu->addAction("Close Window", QKeySequence(tr("Ctrl+W")), this, &CanvasWindow::handleClose);

    if (showWindow)
        show();
}

CanvasWindow::~CanvasWindow()
{
    if (d_view && d_view->d_p.isActive())
        d_view->d_p.end();
}

bool CanvasWindow::saveSvg(const QString& path)
{
    if (d_view->d_p.isActive())
        d_view->d_p.end();
    QRect br = d_view->d_pic.boundingRect();
    QSize sz = br.isValid() && !br.isEmpty() ? br.size() : d_view->minimumSize();
    if (sz.width() <= 0 || sz.height() <= 0)
        sz = QSize(600, 400);

    QSvgGenerator gen;
    gen.setFileName(path);
    gen.setSize(sz);
    gen.setViewBox(QRect(0, 0, sz.width(), sz.height()));
    gen.setTitle(windowTitle());
    gen.setDescription("Generated by CARA Python Canvas");

    QPainter painter(&gen);
    if (!painter.isActive())
        return false;
    painter.drawPicture(QPoint(0, 0), d_view->d_pic);
    painter.end();
    return true;
}

bool CanvasWindow::savePdf(const QString& path)
{
    if (d_view->d_p.isActive())
        d_view->d_p.end();
    QPrinter printer(QPrinter::HighResolution);
    printer.setOutputFormat(QPrinter::PdfFormat);
    printer.setOutputFileName(path);
    QPainter painter(&printer);
    if (!painter.isActive())
        return false;
    painter.drawPicture(QPoint(0, 0), d_view->d_pic);
    painter.end();
    return true;
}

bool CanvasWindow::savePng(const QString& path, int width, int height)
{
    if (d_view->d_p.isActive())
        d_view->d_p.end();
    QSize sz = d_view->minimumSize();
    if (width > 0 && height > 0)
        sz = QSize(width, height);
    if (sz.width() <= 0 || sz.height() <= 0)
        sz = QSize(600, 400);
    QImage img(sz, QImage::Format_ARGB32);
    img.fill(Qt::white);
    QPainter painter(&img);
    painter.drawPicture(QPoint(0, 0), d_view->d_pic);
    painter.end();
    return img.save(path, "PNG");
}

bool CanvasWindow::savePic(const QString& path)
{
    if (d_view->d_p.isActive())
        d_view->d_p.end();
    return d_view->d_pic.save(path);
}

void CanvasWindow::handleSave()
{
    QString fileName = QFileDialog::getSaveFileName(
        this, "Save Picture", Root::AppAgent::getCurrentDir(), "Picture (*.pic);;SVG (*.svg);;PDF (*.pdf);;PNG (*.png)");
    if (fileName.isNull())
        return;
    bool ok = false;
    if (fileName.endsWith(".svg", Qt::CaseInsensitive))
        ok = saveSvg(fileName);
    else if (fileName.endsWith(".pdf", Qt::CaseInsensitive))
        ok = savePdf(fileName);
    else if (fileName.endsWith(".png", Qt::CaseInsensitive))
        ok = savePng(fileName);
    else {
        if (!fileName.endsWith(".pic", Qt::CaseInsensitive))
            fileName += ".pic";
        ok = savePic(fileName);
    }
    if (!ok)
        QMessageBox::critical(this, "Save Picture", "Picture could not be saved");
}

void CanvasWindow::handleSaveSvg()
{
    QString fileName = QFileDialog::getSaveFileName(
        this, "Export SVG", Root::AppAgent::getCurrentDir(), "Scalable Vector Graphics (*.svg)");
    if (fileName.isNull())
        return;
    if (!fileName.endsWith(".svg", Qt::CaseInsensitive))
        fileName += ".svg";
    if (!saveSvg(fileName))
        QMessageBox::critical(this, "Export SVG", "SVG could not be saved");
}

void CanvasWindow::handleLoad()
{
    QString fileName = Gui::getOpenFileName(this, "Load Picture", Root::AppAgent::getCurrentDir(), "*.pic");
    if (fileName.isNull())
        return;
    if (d_view->d_p.isActive())
        d_view->d_p.end();
    if (!d_view->d_pic.load(fileName))
        QMessageBox::critical(this, "Load Picture", "Picture could not be loaded");
    else
        d_view->update();
}

void CanvasWindow::handlePrint()
{
    QPrinter printer;
    QPrintDialog dlg(&printer, this);
    if (dlg.exec() == QDialog::Accepted) {
        if (d_view->d_p.isActive())
            d_view->d_p.end();
        QPainter paint(&printer);
        paint.drawPicture(QPoint(0, 0), d_view->d_pic);
    }
}

void CanvasWindow::handleClose()
{
    close();
}

CanvasWindow* CanvasHandle::check() const
{
    if (ptr.isNull())
        throw std::runtime_error("Canvas window has been closed");
    return ptr.data();
}

static CanvasView* checkActivePainter(const CanvasHandle& h)
{
    CanvasView* v = h.check()->view();
    if (!v->d_p.isActive())
        throw std::runtime_error("'begin()' has not been called on Canvas");
    return v;
}

void initPlotModule(py::module_& m)
{
    // --- ContourPlot ---
    py::class_<ContourPlotObj> cpCls(m, "ContourPlot");
    cpCls.def(py::init<>());
    cpCls.def(py::init<const Buffer&>(), py::arg("buffer"));
    defDual(cpCls, "set_buffer", "setBuffer", &ContourPlotObj::setBuffer, py::arg("buffer"));
    defDual(cpCls, "set_pos_color", "setPosColor", [](ContourPlotObj& o, const std::string& c) {
        o.setPosColor(toQString(c));
    }, py::arg("color"));
    defDual(cpCls, "set_neg_color", "setNegColor", [](ContourPlotObj& o, const std::string& c) {
        o.setNegColor(toQString(c));
    }, py::arg("color"));
    defDual(cpCls, "set_line_width", "setLineWidth", &ContourPlotObj::setLineWidth, py::arg("width"));
    defDual(cpCls, "set_params", "setParams",
            [](ContourPlotObj& o, double factor, double threshold, const std::string& opt) {
        o.setParams(factor, threshold, toQString(opt));
    }, py::arg("factor"), py::arg("threshold"), py::arg("option") = std::string());
    defDual(cpCls, "to_point", "toPoint", &ContourPlotObj::toPoint,
            py::arg("dim"), py::arg("orig"), py::arg("width"), py::arg("ppm"));
    defDual(cpCls, "to_ppm", "toPpm", &ContourPlotObj::toPpm,
            py::arg("dim"), py::arg("orig"), py::arg("width"), py::arg("x"));

    // --- SlicePlot ---
    py::class_<SlicePlotObj> spCls(m, "SlicePlot");
    spCls.def(py::init<int>(), py::arg("dim") = 1);
    spCls.def(py::init<int, const Buffer&>(), py::arg("dim"), py::arg("buffer"));
    defDual(spCls, "set_buffer", "setBuffer", &SlicePlotObj::setBuffer, py::arg("buffer"));
    defDual(spCls, "get_dimension", "getDimension", &SlicePlotObj::getDimension);
    defDual(spCls, "set_color", "setColor", [](SlicePlotObj& o, const std::string& c) {
        o.setColor(toQString(c));
    }, py::arg("color"));
    defDual(spCls, "get_min_max", "getMinMax", [](const SlicePlotObj& o) {
        auto p = o.getMinMax();
        return py::make_tuple(p.first, p.second);
    });
    defDual(spCls, "set_min_max", "setMinMax", &SlicePlotObj::setMinMax, py::arg("min"), py::arg("max"));
    defDual(spCls, "recalc_min_max", "recalcMinMax", &SlicePlotObj::recalcMinMax);
    defDual(spCls, "set_auto_scale", "setAutoScale", &SlicePlotObj::setAutoScale,
            py::arg("on") = true, py::arg("symmetric") = false);
    defDual(spCls, "to_point", "toPoint", &SlicePlotObj::toPoint,
            py::arg("orig"), py::arg("width"), py::arg("ppm"));
    defDual(spCls, "to_ppm", "toPpm", &SlicePlotObj::toPpm,
            py::arg("orig"), py::arg("width"), py::arg("x"));

    // --- Canvas ---
    py::class_<CanvasHandle> cvCls(m, "Canvas");
    cvCls.def(py::init([](bool showWindow) {
        return CanvasHandle(new CanvasWindow(showWindow));
    }), py::arg("show") = true);

    cvCls.def("begin", [](CanvasHandle& h) {
        CanvasView* v = h.check()->view();
        if (v->d_p.isActive())
            throw std::runtime_error("'begin()' has already been called");
        v->d_p.begin(&v->d_pic);
    });
    cvCls.def("commit", [](CanvasHandle& h) {
        CanvasView* v = checkActivePainter(h);
        v->d_p.end();
        v->update();
    });
    defDual(cvCls, "set_size", "setSize", [](CanvasHandle& h, int w, int hh) {
        h.check()->view()->setMinimumSize(w, hh);
    }, py::arg("w"), py::arg("h"));
    defDual(cvCls, "set_window_size", "setWindowSize", [](CanvasHandle& h, int w, int hh) {
        h.check()->resize(w, hh);
    }, py::arg("w"), py::arg("h"));
    defDual(cvCls, "set_caption", "setCaption", [](CanvasHandle& h, const std::string& t) {
        h.check()->setWindowTitle(toQString(t));
    }, py::arg("title"));
    defDual(cvCls, "set_bg_color", "setBgColor", [](CanvasHandle& h, const std::string& c) {
        CanvasView* v = h.check()->view();
        QPalette pal = v->palette();
        pal.setColor(QPalette::Window, QColor(toQString(c)));
        v->setPalette(pal);
    }, py::arg("color"));
    defDual(cvCls, "set_pen", "setPen", [](CanvasHandle& h, const std::string& c, double width) {
        checkActivePainter(h)->d_p.setPen(QPen(QColor(toQString(c)), width));
    }, py::arg("color"), py::arg("width") = 1.0);
    defDual(cvCls, "set_brush", "setBrush", [](CanvasHandle& h, py::object c) {
        CanvasView* v = checkActivePainter(h);
        if (c.is_none())
            v->d_p.setBrush(QBrush());
        else
            v->d_p.setBrush(QBrush(QColor(pyToQString(c))));
    }, py::arg("color") = py::none());
    defDual(cvCls, "set_font", "setFont",
            [](CanvasHandle& h, const std::string& name, int ptSize, bool bold, bool italic) {
        checkActivePainter(h)->d_p.setFont(QFont(toQString(name), ptSize, bold ? QFont::Bold : QFont::Normal, italic));
    }, py::arg("name"), py::arg("size") = 10, py::arg("bold") = false, py::arg("italic") = false);
    defDual(cvCls, "get_bounding", "getBounding", [](CanvasHandle& h, const std::string& text) {
        QRect r = checkActivePainter(h)->d_p.fontMetrics().boundingRect(toQString(text));
        return py::make_tuple(r.width(), r.height());
    }, py::arg("text"));
    defDual(cvCls, "move_to", "moveTo", [](CanvasHandle& h, int x, int y) {
        checkActivePainter(h)->d_pt = QPoint(x, y);
    }, py::arg("x"), py::arg("y"));
    defDual(cvCls, "line_to", "lineTo", [](CanvasHandle& h, int x, int y) {
        CanvasView* v = checkActivePainter(h);
        QPoint to(x, y);
        v->d_p.drawLine(v->d_pt, to);
        v->d_pt = to;
    }, py::arg("x"), py::arg("y"));
    defDual(cvCls, "draw_point", "drawPoint", [](CanvasHandle& h, int x, int y) {
        checkActivePainter(h)->d_p.drawPoint(x, y);
    }, py::arg("x"), py::arg("y"));
    defDual(cvCls, "draw_line", "drawLine", [](CanvasHandle& h, int x1, int y1, int x2, int y2) {
        checkActivePainter(h)->d_p.drawLine(x1, y1, x2, y2);
    }, py::arg("x1"), py::arg("y1"), py::arg("x2"), py::arg("y2"));
    defDual(cvCls, "draw_rect", "drawRect", [](CanvasHandle& h, int x, int y, int w, int hh) {
        checkActivePainter(h)->d_p.drawRect(x, y, w, hh);
    }, py::arg("x"), py::arg("y"), py::arg("w"), py::arg("h"));
    defDual(cvCls, "fill_rect", "fillRect", [](CanvasHandle& h, int x, int y, int w, int hh, const std::string& c) {
        checkActivePainter(h)->d_p.fillRect(x, y, w, hh, QColor(toQString(c)));
    }, py::arg("x"), py::arg("y"), py::arg("w"), py::arg("h"), py::arg("color"));
    defDual(cvCls, "draw_ellipse", "drawEllipse", [](CanvasHandle& h, int x, int y, int w, int hh) {
        checkActivePainter(h)->d_p.drawEllipse(x, y, w, hh);
    }, py::arg("x"), py::arg("y"), py::arg("w"), py::arg("h"));
    defDual(cvCls, "draw_text", "drawText", [](CanvasHandle& h, int x, int y, const std::string& text) {
        checkActivePainter(h)->d_p.drawText(x, y, toQString(text));
    }, py::arg("x"), py::arg("y"), py::arg("text"));
    defDual(cvCls, "set_zoom_factor", "setZoomFactor", [](CanvasHandle& h, double f) {
        checkActivePainter(h)->d_p.scale(f, f);
    }, py::arg("factor"));

    // Native C++ contour & slice rendering directly into QPicture (zero Python overhead per contour!)
    defDual(cvCls, "draw_contour", "drawContour",
            [](CanvasHandle& h, ContourPlotObj& cp, double x, double y, double w, double hh) {
        CanvasView* v = checkActivePainter(h);
        Allocation a(Viewport::toTwip(x), Viewport::toTwip(y), Viewport::toTwip(w), Viewport::toTwip(hh));
        Requisition r;
        Canvas c;
        QRegion clip = v->d_p.hasClipping()
            ? v->d_p.clipRegion()
            : QRegion(QRect(int(x) - 2, int(y) - 2, int(w) + 4, int(hh) + 4));
        c.begin(cp.viewport(), &v->d_p, clip, true);
        cp.viewer()->changed();
        cp.viewer()->request(r);
        cp.viewer()->allocate(a);
        cp.viewer()->draw(c, a);
        c.commit();
    }, py::arg("plot"), py::arg("x"), py::arg("y"), py::arg("w"), py::arg("h"));

    defDual(cvCls, "draw_slice", "drawSlice",
            [](CanvasHandle& h, SlicePlotObj& sp, double x, double y, double w, double hh) {
        CanvasView* v = checkActivePainter(h);
        Allocation a(Viewport::toTwip(x), Viewport::toTwip(y), Viewport::toTwip(w), Viewport::toTwip(hh));
        Requisition r;
        Canvas c;
        QRegion clip = v->d_p.hasClipping()
            ? v->d_p.clipRegion()
            : QRegion(QRect(int(x) - 2, int(y) - 2, int(w) + 4, int(hh) + 4));
        c.begin(sp.viewport(), &v->d_p, clip, true);
        sp.viewer()->changed();
        sp.viewer()->request(r);
        sp.viewer()->allocate(a);
        sp.viewer()->draw(c, a);
        c.commit();
    }, py::arg("plot"), py::arg("x"), py::arg("y"), py::arg("w"), py::arg("h"));

    // Modern vector & raster export methods
    defDual(cvCls, "save_svg", "saveSvg", [](CanvasHandle& h, const std::string& path) {
        if (!h.check()->saveSvg(toQString(path)))
            throw std::runtime_error("Failed to save SVG: " + path);
    }, py::arg("path"));
    defDual(cvCls, "save_pdf", "savePdf", [](CanvasHandle& h, const std::string& path) {
        if (!h.check()->savePdf(toQString(path)))
            throw std::runtime_error("Failed to save PDF: " + path);
    }, py::arg("path"));
    defDual(cvCls, "save_png", "savePng", [](CanvasHandle& h, const std::string& path, int w, int hh) {
        if (!h.check()->savePng(toQString(path), w, hh))
            throw std::runtime_error("Failed to save PNG: " + path);
    }, py::arg("path"), py::arg("width") = 0, py::arg("height") = 0);
    defDual(cvCls, "save_pic", "savePic", [](CanvasHandle& h, const std::string& path) {
        if (!h.check()->savePic(toQString(path)))
            throw std::runtime_error("Failed to save PIC: " + path);
    }, py::arg("path"));

    defDual(cvCls, "show_maximized", "showMaximized", [](CanvasHandle& h) { h.check()->showMaximized(); });
    defDual(cvCls, "show_minimized", "showMinimized", [](CanvasHandle& h) { h.check()->showMinimized(); });
    defDual(cvCls, "show_full_screen", "showFullScreen", [](CanvasHandle& h) { h.check()->showFullScreen(); });
    defDual(cvCls, "show_normal", "showNormal", [](CanvasHandle& h) { h.check()->showNormal(); });
    cvCls.def("show", [](CanvasHandle& h) { h.check()->show(); });
    cvCls.def("close", [](CanvasHandle& h) { h.check()->close(); });
    defDual(cvCls, "widget_ptr", "widgetPtr", [](const CanvasHandle& h) -> std::uintptr_t {
        return reinterpret_cast<std::uintptr_t>(h.ptr.data());
    });

    // Module-level factories
    defDual(m, "create_canvas", "createCanvas", [](bool showWindow) {
        return CanvasHandle(new CanvasWindow(showWindow));
    }, py::arg("show") = true);
    defDual(m, "create_contour", "createContour", [](py::object bufObj) {
        if (bufObj.is_none())
            return ContourPlotObj();
        return ContourPlotObj(bufObj.cast<const Buffer&>());
    }, py::arg("buffer") = py::none());
    defDual(m, "create_slice", "createSlice", [](int dim1, py::object bufObj) {
        if (bufObj.is_none())
            return SlicePlotObj(dim1);
        return SlicePlotObj(dim1, bufObj.cast<const Buffer&>());
    }, py::arg("dim") = 1, py::arg("buffer") = py::none());
}

} // namespace Py
