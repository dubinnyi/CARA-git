/*
 * Copyright 2000-2026 Rochus Keller & CARA contributors
 *
 * pybind11 bindings for Star::StarParser (NMR-STAR / BMRB parser).
 */

#include <PyScript/PyCompat.h>
#include <PyScript/PyModules.h>
#include <Star/StarParser.h>
#include <Root/TextFile.h>

#include <QBuffer>
#include <QVariant>
#include <stdexcept>

namespace Py
{
using namespace Star;

static py::object starVariantToPy(const QVariant& v)
{
    if (!v.isValid() || v.isNull())
        return py::none();
    if (v.canConvert<StarParser::Loop::Table>())
        return py::none();
    if (v.canConvert<StarParser::Reference>())
        return py::cast(v.value<StarParser::Reference>());
    if (v.typeId() == QMetaType::QVariantMap) {
        QVariantMap map = v.toMap();
        py::dict d;
        for (auto it = map.constBegin(); it != map.constEnd(); ++it)
            d[py::str(toStdUtf8(it.key()))] = starVariantToPy(it.value());
        return d;
    }
    if (v.typeId() == QMetaType::QVariantList) {
        QVariantList lst = v.toList();
        py::list out;
        for (const QVariant& item : lst)
            out.append(starVariantToPy(item));
        return out;
    }
    if (v.typeId() == QMetaType::Bool)
        return py::bool_(v.toBool());
    if (v.typeId() == QMetaType::Int || v.typeId() == QMetaType::LongLong)
        return py::int_(v.toLongLong());
    if (v.typeId() == QMetaType::Double || v.typeId() == QMetaType::Float)
        return py::float_(v.toDouble());
    return py::str(toStdUtf8(v.toString()));
}

void initStarModule(py::module_& m)
{
    // --- StarRef ---
    py::class_<StarParser::Reference> refCls(m, "StarRef");
    defDual(refCls, "get_source", "getSource", [](const StarParser::Reference& r) { return starVariantToPy(r.d_source); });
    defDual(refCls, "get_block", "getBlock", [](const StarParser::Reference& r) { return starVariantToPy(r.d_block); });
    defDual(refCls, "get_frame", "getFrame", [](const StarParser::Reference& r) { return starVariantToPy(r.d_frame); });
    defDual(refCls, "get_item", "getItem", [](const StarParser::Reference& r) { return starVariantToPy(r.d_item); });
    defDual(refCls, "get_key", "getKey", [](const StarParser::Reference& r) { return starVariantToPy(r.d_key); });

    // --- StarTable ---
    py::class_<StarParser::Loop::Table> tblCls(m, "StarTable");
    defDual(tblCls, "get_row_count", "getRowCount", [](const StarParser::Loop::Table& t) { return int(t.count()); });
    tblCls.def("__len__", [](const StarParser::Loop::Table& t) { return int(t.count()); });
    defDual(tblCls, "get_row", "getRow", [](const StarParser::Loop::Table& t, int row1) {
        int row = row1 - 1;
        if (row < 0 || row >= t.size())
            throw std::out_of_range("Row number out of range");
        const QVariantList& vl = t.at(row);
        py::list out;
        for (int i = 0; i < vl.size(); ++i) {
            if (vl[i].canConvert<StarParser::Loop::Table>())
                break;
            out.append(starVariantToPy(vl[i]));
        }
        return out;
    }, py::arg("row"));
    auto fnGetCell = [](const StarParser::Loop::Table& t, int row1, int col1) -> py::object {
        int row = row1 - 1;
        if (row < 0 || row >= t.size())
            throw std::out_of_range("Row number out of range");
        const QVariantList& vl = t.at(row);
        int col = col1 - 1;
        if (col < 0 || col >= vl.size() || vl[col].canConvert<StarParser::Loop::Table>())
            return py::none();
        return starVariantToPy(vl[col]);
    };
    defDual(tblCls, "get_value", "getValue", fnGetCell, py::arg("row"), py::arg("col"));
    defDual(tblCls, "get_cell", "getCell", fnGetCell, py::arg("row"), py::arg("col"));
    auto fnGetSubTable = [](const StarParser::Loop::Table& t, int row1) -> py::object {
        int row = row1 - 1;
        if (row < 0 || row >= t.size())
            throw std::out_of_range("Row number out of range");
        const QVariantList& vl = t.at(row);
        if (vl.isEmpty() || !vl.last().canConvert<StarParser::Loop::Table>())
            return py::none();
        return py::cast(vl.last().value<StarParser::Loop::Table>());
    };
    defDual(tblCls, "get_table", "getTable", fnGetSubTable, py::arg("row"));
    defDual(tblCls, "get_sub_table", "getSubTable", fnGetSubTable, py::arg("row"));

    // --- StarLoop ---
    py::class_<StarParser::Loop> loopCls(m, "StarLoop");
    defDual(loopCls, "get_table", "getTable", [](const StarParser::Loop& l) { return l.d_table; });
    defDual(loopCls, "get_header_count", "getHeaderCount", [](const StarParser::Loop& l) { return int(l.d_headers.size()); });
    defDual(loopCls, "get_header", "getHeader", [](const StarParser::Loop& l, int level1) {
        int row = level1 - 1;
        if (row < 0 || row >= l.d_headers.size())
            throw std::out_of_range("No header on given level");
        py::list out;
        for (const QString& h : l.d_headers[row])
            out.append(py::str(toStdUtf8(h)));
        return out;
    }, py::arg("level") = 1);

    // --- StarBlock ---
    py::class_<StarParser::Block> blkCls(m, "StarBlock");
    defDual(blkCls, "get_save_frames", "getSaveFrames", [](const StarParser::Block& b) {
        py::dict d;
        for (auto it = b.d_blocks.constBegin(); it != b.d_blocks.constEnd(); ++it)
            d[py::str(toStdUtf8(it.key()))] = py::cast(it.value());
        return d;
    });
    defDual(blkCls, "get_save_frame", "getSaveFrame", [](const StarParser::Block& b, const std::string& name) -> py::object {
        auto it = b.d_blocks.find(toQString(name));
        return it == b.d_blocks.end() ? py::none() : py::cast(it.value());
    }, py::arg("name"));
    defDual(blkCls, "get_values", "getValues", [](const StarParser::Block& b) {
        py::dict d;
        for (auto it = b.d_items.constBegin(); it != b.d_items.constEnd(); ++it)
            d[py::str(toStdUtf8(it.key()))] = starVariantToPy(it.value());
        return d;
    });
    defDual(blkCls, "get_value", "getValue", [](const StarParser::Block& b, const std::string& name) -> py::object {
        auto it = b.d_items.find(toQString(name));
        return it == b.d_items.end() ? py::none() : starVariantToPy(it.value());
    }, py::arg("name"));
    defDual(blkCls, "get_loop_count", "getLoopCount", [](const StarParser::Block& b) { return int(b.d_loops.size()); });
    defDual(blkCls, "get_loop", "getLoop", [](const StarParser::Block& b, int idx1) {
        int i = idx1 - 1;
        if (i < 0 || i >= b.d_loops.size())
            throw std::out_of_range("Loop index out of range");
        return b.d_loops[i];
    }, py::arg("index") = 1);
    defDual(blkCls, "is_empty", "isEmpty", [](const StarParser::Block& b) {
        return b.d_blocks.isEmpty() && b.d_items.isEmpty() && b.d_loops.isEmpty();
    });

    // --- StarFile ---
    py::class_<StarParser> fileCls(m, "StarFile");
    defDual(fileCls, "get_global_block", "getGlobalBlock", [](const StarParser& p) { return p.getGlobal(); });
    defDual(fileCls, "get_error", "getError", [](const StarParser& p) { return toStdUtf8(p.getError()); });
    defDual(fileCls, "is_valid", "isValid", [](const StarParser& p) { return p.getError().isEmpty(); });
    defDual(fileCls, "is_new_syntax", "isNewSyntax", [](const StarParser& p) { return p.isNewSyntax(); });
    defDual(fileCls, "get_data_block", "getDataBlock", [](const StarParser& p, const std::string& name) -> py::object {
        auto it = p.getBlocks().find(toQString(name));
        return it == p.getBlocks().end() ? py::none() : py::cast(it.value());
    }, py::arg("name"));
    defDual(fileCls, "get_data_blocks", "getDataBlocks", [](const StarParser& p) {
        py::dict d;
        for (auto it = p.getBlocks().constBegin(); it != p.getBlocks().constEnd(); ++it)
            d[py::str(toStdUtf8(it.key()))] = py::cast(it.value());
        return d;
    });

    // --- Module-level functions ---
    defDual(m, "open_document", "openDocument",
            [](const std::string& path, const std::string& coding, bool newSyntax, bool errorException) {
        QString qPath = toQString(path);
        QByteArray qCoding = QByteArray(coding.c_str());
        StarParser p;
        {
            py::gil_scoped_release release;
            QByteArray data;
            if (!Root::readTextFile(qPath, data)) {
                if (errorException)
                    throw std::runtime_error("Cannot open STAR file for reading: " + path);
                return p;
            }
            QBuffer buf(&data);
            buf.open(QIODevice::ReadOnly);
            p.setNewSyntax(newSyntax);
            if (!p.parse(&buf, qCoding) && errorException)
                throw std::runtime_error("Error parsing STAR file: " + toStdUtf8(p.getError()));
        }
        return p;
    }, py::arg("path"), py::arg("encoding") = std::string("UTF-8"),
       py::arg("new_syntax") = false, py::arg("raise_on_error") = true);

    defDual(m, "parse_document", "parseDocument",
            [](const std::string& content, bool newSyntax, bool errorException) {
        QByteArray data(content.data(), static_cast<int>(content.size()));
        StarParser p;
        {
            py::gil_scoped_release release;
            Root::normalizeTextData(data);
            QBuffer buf(&data);
            buf.open(QIODevice::ReadOnly);
            p.setNewSyntax(newSyntax);
            if (!p.parse(&buf, "UTF-8") && errorException)
                throw std::runtime_error("Error parsing STAR document: " + toStdUtf8(p.getError()));
        }
        return p;
    }, py::arg("content"), py::arg("new_syntax") = false, py::arg("raise_on_error") = true);
}

} // namespace Py
