"""CARA XML DOM wrapper built on Python's xml.etree.ElementTree.

Compatible with legacy CARA `xml.parseDocument` / `xml.createDocument` scripts
while leaving Python's standard library `xml` package untouched.
"""

import xml.etree.ElementTree as ET


class DomElement:
    def __init__(self, elem, doc=None):
        self._elem = elem
        self._doc = doc

    def get_name(self):
        return self._elem.tag

    getName = get_name

    def set_name(self, name):
        self._elem.tag = str(name)

    setName = set_name

    def get_attribute(self, name, default=None):
        return self._elem.attrib.get(str(name), default)

    getAttribute = get_attribute

    def has_attribute(self, name):
        return str(name) in self._elem.attrib

    hasAttribute = has_attribute

    def set_attribute(self, name, value):
        self._elem.attrib[str(name)] = str(value)

    setAttribute = set_attribute

    def remove_attribute(self, name):
        self._elem.attrib.pop(str(name), None)

    removeAttribute = remove_attribute

    def get_attributes(self):
        return dict(self._elem.attrib)

    getAttributes = get_attributes

    def get_text(self):
        return self._elem.text or ""

    getText = get_text

    def set_text(self, text):
        self._elem.text = str(text)

    setText = set_text

    def get_children(self, tag=None):
        if tag is None:
            return [DomElement(c, self._doc) for c in list(self._elem)]
        return [DomElement(c, self._doc) for c in list(self._elem) if c.tag == tag]

    getChildren = get_children

    def get_first_child(self, tag=None):
        children = self.get_children(tag)
        return children[0] if children else None

    getFirstChild = get_first_child

    def create_element(self, name):
        child = ET.SubElement(self._elem, str(name))
        return DomElement(child, self._doc)

    createElement = create_element

    def append_child(self, child):
        if isinstance(child, DomElement):
            self._elem.append(child._elem)
            return child
        raise TypeError("append_child expects a DomElement")

    appendChild = append_child

    def remove_child(self, child):
        if isinstance(child, DomElement):
            self._elem.remove(child._elem)

    removeChild = remove_child

    def __iter__(self):
        return iter(self.get_children())

    def __len__(self):
        return len(self._elem)

    def __repr__(self):
        return f"<DomElement {self._elem.tag!r}>"


class DomDocument:
    def __init__(self, root_elem=None):
        self._root = root_elem

    def get_document_element(self):
        return DomElement(self._root, self) if self._root is not None else None

    getDocumentElement = get_document_element

    def create_element(self, name):
        elem = ET.Element(str(name))
        if self._root is None:
            self._root = elem
        return DomElement(elem, self)

    createElement = create_element

    def save_to_file(self, path, encoding="utf-8"):
        if self._root is None:
            raise ValueError("Cannot save empty XML document")
        tree = ET.ElementTree(self._root)
        try:
            ET.indent(tree, space="  ")
        except AttributeError:
            pass
        tree.write(str(path), encoding=encoding, xml_declaration=True)

    saveToFile = save_to_file

    def to_xml(self):
        if self._root is None:
            return ""
        return ET.tostring(self._root, encoding="unicode")

    toXml = to_xml


def parse_document(path_or_xml):
    text = str(path_or_xml)
    if text.lstrip().startswith("<"):
        root = ET.fromstring(text)
    else:
        tree = ET.parse(text)
        root = tree.getroot()
    return DomDocument(root)


parseDocument = parse_document


def open_document(path):
    tree = ET.parse(str(path))
    return DomDocument(tree.getroot())


openDocument = open_document


def create_document(root_name=None):
    root = ET.Element(str(root_name)) if root_name else None
    return DomDocument(root)


createDocument = create_document
