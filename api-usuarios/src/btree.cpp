#include "btree.hpp"

namespace tecflix::users {

BTree::BTree(const std::string& path, std::size_t cacheCapacity, common::MetricSink* sink)
    : pages_(path, cacheCapacity, sink) {}

std::optional<std::uint64_t> BTree::find(std::uint64_t key) {
    PageId id = pages_.root();
    while (id != kNoPage) {
        const Node node = pages_.read(id);
        int i = 0;
        while (i < node.count && key > node.keys[i]) ++i;
        if (i < node.count && node.keys[i] == key) return node.values[i];
        if (node.leaf) return std::nullopt;
        id = node.children[i];
    }
    return std::nullopt;
}

void BTree::upsert(std::uint64_t key, std::uint64_t value) {
    // 1) Si la clave ya existe, solo se actualiza el valor en su página.
    PageId id = pages_.root();
    while (id != kNoPage) {
        Node node = pages_.read(id);
        int i = 0;
        while (i < node.count && key > node.keys[i]) ++i;
        if (i < node.count && node.keys[i] == key) {
            node.values[i] = value;
            pages_.write(id, node);
            pages_.sync();
            return;
        }
        if (node.leaf) break;
        id = node.children[i];
    }

    // 2) Clave nueva: primer inserto crea la raíz.
    if (pages_.root() == kNoPage) {
        Node leaf;
        const PageId rootId = pages_.allocate();
        pages_.write(rootId, leaf);
        pages_.setRoot(rootId);
    }

    // 3) Si la raíz está llena, el árbol crece en altura antes de insertar.
    PageId rootId = pages_.root();
    Node root = pages_.read(rootId);
    if (root.count == kMaxKeys) {
        Node newRoot;
        newRoot.leaf = 0;
        newRoot.children[0] = rootId;
        const PageId newRootId = pages_.allocate();
        splitChild(newRootId, newRoot, 0);
        pages_.setRoot(newRootId);
        rootId = newRootId;
        root = newRoot;
    }
    insertNonFull(rootId, root, key, value);
    pages_.setEntries(pages_.entries() + 1);
    pages_.sync();  // un único flush por operación
}

void BTree::splitChild(PageId parentId, Node& parent, int index) {
    const PageId childId = parent.children[index];
    Node child = pages_.read(childId);

    Node sibling;
    sibling.leaf = child.leaf;
    sibling.count = kMinDegree - 1;
    for (int j = 0; j < kMinDegree - 1; ++j) {
        sibling.keys[j] = child.keys[j + kMinDegree];
        sibling.values[j] = child.values[j + kMinDegree];
    }
    if (!child.leaf) {
        for (int j = 0; j < kMinDegree; ++j) sibling.children[j] = child.children[j + kMinDegree];
    }
    const std::uint64_t medianKey = child.keys[kMinDegree - 1];
    const std::uint64_t medianValue = child.values[kMinDegree - 1];
    child.count = kMinDegree - 1;

    for (int j = parent.count; j > index; --j) parent.children[j + 1] = parent.children[j];
    const PageId siblingId = pages_.allocate();
    parent.children[index + 1] = siblingId;
    for (int j = parent.count - 1; j >= index; --j) {
        parent.keys[j + 1] = parent.keys[j];
        parent.values[j + 1] = parent.values[j];
    }
    parent.keys[index] = medianKey;
    parent.values[index] = medianValue;
    ++parent.count;

    pages_.write(childId, child);
    pages_.write(siblingId, sibling);
    pages_.write(parentId, parent);
}

void BTree::insertNonFull(PageId id, Node node, std::uint64_t key, std::uint64_t value) {
    while (true) {
        int i = node.count - 1;
        if (node.leaf) {
            while (i >= 0 && key < node.keys[i]) {
                node.keys[i + 1] = node.keys[i];
                node.values[i + 1] = node.values[i];
                --i;
            }
            node.keys[i + 1] = key;
            node.values[i + 1] = value;
            ++node.count;
            pages_.write(id, node);
            return;
        }
        while (i >= 0 && key < node.keys[i]) --i;
        ++i;
        Node child = pages_.read(node.children[i]);
        if (child.count == kMaxKeys) {
            splitChild(id, node, i);
            if (key > node.keys[i]) ++i;
            child = pages_.read(node.children[i]);
        }
        id = node.children[i];
        node = child;
    }
}

}  // namespace tecflix::users
