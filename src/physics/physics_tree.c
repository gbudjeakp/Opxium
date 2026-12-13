#include "physics_internal.h"
#include <stdlib.h>

#define LEAF_SIZE 4

static float middle(const OPXBounds* b, int axis) { return b->min.v[axis] + b->max.v[axis]; }   // times two

static OPXBounds bounds_of(const OPXTree* tree, uint32_t first, uint32_t count) {
    OPXBounds all = tree->bounds[tree->items[first]];
    for (uint32_t i = 1; i < count; i++) {
        const OPXBounds* b = &tree->bounds[tree->items[first + i]];
        for (int k = 0; k < 3; k++) {
            if (b->min.v[k] < all.min.v[k]) all.min.v[k] = b->min.v[k];
            if (b->max.v[k] > all.max.v[k]) all.max.v[k] = b->max.v[k];
        }
    }
    return all;
}

// Reorders items so that the lower half along `axis` comes first (quickselect: like quicksort,
// but only the side that contains the middle is looked at again)
static void split_in_half(OPXTree* tree, uint32_t first, uint32_t count, int axis) {
    int64_t lo = first, hi = (int64_t)first + count - 1, half = first + count / 2;
    while (lo < hi) {
        float pivot = middle(&tree->bounds[tree->items[lo + (hi - lo) / 2]], axis);
        int64_t i = lo, j = hi;
        while (i <= j) {
            while (middle(&tree->bounds[tree->items[i]], axis) < pivot) i++;
            while (middle(&tree->bounds[tree->items[j]], axis) > pivot) j--;
            if (i > j) break;
            uint32_t swap = tree->items[i];
            tree->items[i++] = tree->items[j];
            tree->items[j--] = swap;
        }
        if (half <= j) hi = j;
        else if (half >= i) lo = i;
        else break;
    }
}

static void build(OPXTree* tree, uint32_t nodeIndex, uint32_t first, uint32_t count) {
    OPXTreeNode* node = &tree->nodes[nodeIndex];
    node->bounds = bounds_of(tree, first, count);
    if (count <= LEAF_SIZE) {
        node->first = first;
        node->count = count;
        return;
    }
    int axis = 0;   // split the longest side
    Vec3 size = vec3_sub(node->bounds.max, node->bounds.min);
    if (size.y > size.v[axis]) axis = 1;
    if (size.z > size.v[axis]) axis = 2;
    split_in_half(tree, first, count, axis);

    uint32_t children = tree->nodeCount;
    tree->nodeCount += 2;
    node->first = children;
    node->count = 0;
    build(tree, children, first, count / 2);
    build(tree, children + 1, first + count / 2, count - count / 2);
}

bool opx_tree_build(OPXTree* tree) {
    tree->nodeCount = 0;
    if (tree->itemCount == 0) return true;
    // Every leaf but the root holds more than LEAF_SIZE / 2 - 1 items, so this is always enough
    if (!opx_physics_reserve(&tree->nodes, &tree->nodeCapacity, tree->itemCount * 2, sizeof(*tree->nodes)))
        return false;
    tree->nodeCount = 1;
    build(tree, 0, 0, tree->itemCount);
    return true;
}

void opx_tree_free(OPXTree* tree) {
    free(tree->nodes);
    free(tree->items);
    free(tree->bounds);
}
