/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * Native C++ spectrum plotting & vector SVG export for Python scripts (cara.plot).
 */

#ifndef NAF_PYQT_PYPLOT_H
#define NAF_PYQT_PYPLOT_H

#include <PyScript/PyCompat.h>

#include <Lexi/Viewport.h>
#include <SpecView/SpecViewer.h>
#include <SpecView/SpecBufferMdl.h>
#include <SpecView/ContourView.h>
#include <SpecView/SliceView.h>
#include <Spec/Buffer.h>

#include <QMainWindow>
#include <QPainter>
#include <QPicture>
#include <QPoint>
#include <QPointer>
#include <QWidget>
#include <memory>

namespace Py
{
class ContourPlotObj
{
public:
    ContourPlotObj();
    explicit ContourPlotObj(const Spec::Buffer& buf);

    void setBuffer(const Spec::Buffer& buf);
    void setPosColor(const QString& color);
    void setNegColor(const QString& color);
    void setLineWidth(double pt);
    void setParams(double factor, double threshold, const QString& option = QString());
    double toPoint(int dim1, double orig, double width, double ppm) const;
    double toPpm(int dim1, double orig, double width, double x) const;

    Lexi::Viewport* viewport() const { return d_vp.get(); }
    Spec::SpecViewer* viewer() const { return d_viewer.deref(); }

private:
    std::shared_ptr<Lexi::Viewport> d_vp;
    Root::Ref<Spec::SpecViewer> d_viewer;
    Root::Ref<Spec::SpecBufferMdl> d_buf;
    Root::Ref<Spec::ContourView> d_cv;
};

class SlicePlotObj
{
public:
    explicit SlicePlotObj(int dim1 = 1);
    SlicePlotObj(int dim1, const Spec::Buffer& buf);

    void setBuffer(const Spec::Buffer& buf);
    int getDimension() const;
    void setColor(const QString& color);
    std::pair<double, double> getMinMax() const;
    void setMinMax(double mn, double mx);
    void recalcMinMax();
    void setAutoScale(bool on = true, bool symmetric = false);
    double toPoint(double orig, double width, double ppm) const;
    double toPpm(double orig, double width, double x) const;

    Lexi::Viewport* viewport() const { return d_vp.get(); }
    Spec::SpecViewer* viewer() const { return d_viewer.deref(); }

private:
    std::shared_ptr<Lexi::Viewport> d_vp;
    Root::Ref<Spec::SpecViewer> d_viewer;
    Root::Ref<Spec::SpecBufferMdl> d_buf;
    Root::Ref<Spec::SliceView> d_sv;
};

class CanvasView : public QWidget
{
    Q_OBJECT
public:
    explicit CanvasView(QWidget* parent = nullptr);

    QPicture d_pic;
    QPainter d_p;
    QPoint d_pt;

protected:
    void paintEvent(QPaintEvent* e) override;
};

class CanvasWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit CanvasWindow(bool showWindow = true, QWidget* parent = nullptr);
    ~CanvasWindow() override;

    CanvasView* view() const { return d_view; }

    bool saveSvg(const QString& path);
    bool savePdf(const QString& path);
    bool savePng(const QString& path, int width = 0, int height = 0);
    bool savePic(const QString& path);

public slots:
    void handleSave();
    void handleSaveSvg();
    void handleLoad();
    void handlePrint();
    void handleClose();

private:
    CanvasView* d_view = nullptr;
};

struct CanvasHandle
{
    QPointer<CanvasWindow> ptr;
    CanvasHandle() = default;
    explicit CanvasHandle(CanvasWindow* w) : ptr(w) {}
    CanvasWindow* check() const;
};

} // namespace Py

#endif // NAF_PYQT_PYPLOT_H
