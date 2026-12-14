/*
 * Freestanding C++17 ABI + basic_string Instantiation for LiteHTML + Gumbo
 */
#include <stddef.h>
#include <stdint.h>
#include <pthread.h>

/* Force full header instantiation of std::basic_string<char> (-fno-exceptions) */
#include <bits/c++config.h>
#undef _GLIBCXX_EXTERN_TEMPLATE
#define _GLIBCXX_EXTERN_TEMPLATE -1
#include <string>
#include <memory>
#ifdef __i386__
#include <map>
#include <list>
#endif

template class std::__cxx11::basic_string<char>;

extern "C" {
void *malloc(size_t size);
void  free(void *ptr);
void  abort(void);
}

void *operator new(size_t size) { return malloc(size ? size : 1); }
void *operator new[](size_t size) { return malloc(size ? size : 1); }
void operator delete(void *ptr) noexcept { if (ptr) free(ptr); }
void operator delete[](void *ptr) noexcept { if (ptr) free(ptr); }
void operator delete(void *ptr, size_t) noexcept { if (ptr) free(ptr); }
void operator delete[](void *ptr, size_t) noexcept { if (ptr) free(ptr); }
void *operator new(size_t size, const std::nothrow_t &) noexcept { return malloc(size ? size : 1); }
void *operator new[](size_t size, const std::nothrow_t &) noexcept { return malloc(size ? size : 1); }
void *operator new(size_t size, std::align_val_t) { return malloc(size ? size : 1); }
void *operator new[](size_t size, std::align_val_t) { return malloc(size ? size : 1); }
void operator delete(void *ptr, std::align_val_t) noexcept { if (ptr) free(ptr); }
void operator delete[](void *ptr, std::align_val_t) noexcept { if (ptr) free(ptr); }
void operator delete(void *ptr, size_t, std::align_val_t) noexcept { if (ptr) free(ptr); }
void operator delete[](void *ptr, size_t, std::align_val_t) noexcept { if (ptr) free(ptr); }

namespace std {
const nothrow_t nothrow{};
void __throw_bad_alloc() { abort(); }
void __throw_bad_array_new_length() { abort(); }
void __throw_length_error(const char *) { abort(); }
void __throw_out_of_range(const char *) { abort(); }
void __throw_out_of_range_fmt(const char *, ...) { abort(); }
void __throw_logic_error(const char *) { abort(); }
void __throw_invalid_argument(const char *) { abort(); }
void __throw_bad_function_call() { abort(); }
void __throw_bad_optional_access() { abort(); }
void __throw_system_error(int) { abort(); }
void __glibcxx_assert_fail(const char *, int, const char *, const char *) noexcept { abort(); }
bool _Sp_make_shared_tag::_S_eq(const type_info &) noexcept { return false; }

#ifdef __i386__
static _Rb_tree_node_base *local_rb_inc(_Rb_tree_node_base *x) noexcept {
    if (x->_M_right) {
        x = x->_M_right;
        while (x->_M_left) x = x->_M_left;
    } else {
        _Rb_tree_node_base *y = x->_M_parent;
        while (x == y->_M_right) { x = y; y = y->_M_parent; }
        if (x->_M_right != y) x = y;
    }
    return x;
}
static _Rb_tree_node_base *local_rb_dec(_Rb_tree_node_base *x) noexcept {
    if (x->_M_color == _S_red && x->_M_parent->_M_parent == x) {
        x = x->_M_right;
    } else if (x->_M_left) {
        _Rb_tree_node_base *y = x->_M_left;
        while (y->_M_right) y = y->_M_right;
        x = y;
    } else {
        _Rb_tree_node_base *y = x->_M_parent;
        while (x == y->_M_left) { x = y; y = y->_M_parent; }
        x = y;
    }
    return x;
}
_Rb_tree_node_base *_Rb_tree_increment(_Rb_tree_node_base *x) throw() { return local_rb_inc(x); }
const _Rb_tree_node_base *_Rb_tree_increment(const _Rb_tree_node_base *x) throw() {
    return local_rb_inc(const_cast<_Rb_tree_node_base *>(x));
}
_Rb_tree_node_base *_Rb_tree_decrement(_Rb_tree_node_base *x) throw() { return local_rb_dec(x); }
const _Rb_tree_node_base *_Rb_tree_decrement(const _Rb_tree_node_base *x) throw() {
    return local_rb_dec(const_cast<_Rb_tree_node_base *>(x));
}
void _Rb_tree_rotate_left(_Rb_tree_node_base *const x, _Rb_tree_node_base *&root) {
    _Rb_tree_node_base *const y = x->_M_right;
    x->_M_right = y->_M_left;
    if (y->_M_left) y->_M_left->_M_parent = x;
    y->_M_parent = x->_M_parent;
    if (x == root) root = y;
    else if (x == x->_M_parent->_M_left) x->_M_parent->_M_left = y;
    else x->_M_parent->_M_right = y;
    y->_M_left = x;
    x->_M_parent = y;
}
void _Rb_tree_rotate_right(_Rb_tree_node_base *const x, _Rb_tree_node_base *&root) {
    _Rb_tree_node_base *const y = x->_M_left;
    x->_M_left = y->_M_right;
    if (y->_M_right) y->_M_right->_M_parent = x;
    y->_M_parent = x->_M_parent;
    if (x == root) root = y;
    else if (x == x->_M_parent->_M_right) x->_M_parent->_M_right = y;
    else x->_M_parent->_M_left = y;
    y->_M_right = x;
    x->_M_parent = y;
}
void _Rb_tree_insert_and_rebalance(const bool insert_left, _Rb_tree_node_base *x,
                                   _Rb_tree_node_base *p, _Rb_tree_node_base &header) throw() {
    _Rb_tree_node_base *&root = header._M_parent;
    x->_M_parent = p; x->_M_left = nullptr; x->_M_right = nullptr; x->_M_color = _S_red;
    if (insert_left) {
        p->_M_left = x;
        if (p == &header) { header._M_parent = x; header._M_right = x; }
        else if (p == header._M_left) header._M_left = x;
    } else {
        p->_M_right = x;
        if (p == header._M_right) header._M_right = x;
    }
    while (x != root && x->_M_parent->_M_color == _S_red) {
        _Rb_tree_node_base *const xpp = x->_M_parent->_M_parent;
        if (x->_M_parent == xpp->_M_left) {
            _Rb_tree_node_base *const y = xpp->_M_right;
            if (y && y->_M_color == _S_red) {
                x->_M_parent->_M_color = _S_black; y->_M_color = _S_black;
                xpp->_M_color = _S_red; x = xpp;
            } else {
                if (x == x->_M_parent->_M_right) { x = x->_M_parent; _Rb_tree_rotate_left(x, root); }
                x->_M_parent->_M_color = _S_black; xpp->_M_color = _S_red;
                _Rb_tree_rotate_right(xpp, root);
            }
        } else {
            _Rb_tree_node_base *const y = xpp->_M_left;
            if (y && y->_M_color == _S_red) {
                x->_M_parent->_M_color = _S_black; y->_M_color = _S_black;
                xpp->_M_color = _S_red; x = xpp;
            } else {
                if (x == x->_M_parent->_M_left) { x = x->_M_parent; _Rb_tree_rotate_right(x, root); }
                x->_M_parent->_M_color = _S_black; xpp->_M_color = _S_red;
                _Rb_tree_rotate_left(xpp, root);
            }
        }
    }
    root->_M_color = _S_black;
}
_Rb_tree_node_base *_Rb_tree_rebalance_for_erase(_Rb_tree_node_base *const z,
                                                 _Rb_tree_node_base &header) throw() {
    _Rb_tree_node_base *&root = header._M_parent;
    _Rb_tree_node_base *&leftmost = header._M_left;
    _Rb_tree_node_base *&rightmost = header._M_right;
    _Rb_tree_node_base *y = z, *x = nullptr, *x_parent = nullptr;
    if (!y->_M_left) x = y->_M_right;
    else if (!y->_M_right) x = y->_M_left;
    else {
        y = y->_M_right;
        while (y->_M_left) y = y->_M_left;
        x = y->_M_right;
    }
    if (y != z) {
        z->_M_left->_M_parent = y; y->_M_left = z->_M_left;
        if (y != z->_M_right) {
            x_parent = y->_M_parent;
            if (x) x->_M_parent = y->_M_parent;
            y->_M_parent->_M_left = x;
            y->_M_right = z->_M_right; z->_M_right->_M_parent = y;
        } else x_parent = y;
        if (root == z) root = y;
        else if (z->_M_parent->_M_left == z) z->_M_parent->_M_left = y;
        else z->_M_parent->_M_right = y;
        y->_M_parent = z->_M_parent;
        _Rb_tree_color tc = y->_M_color; y->_M_color = z->_M_color; z->_M_color = tc;
        y = z;
    } else {
        x_parent = y->_M_parent;
        if (x) x->_M_parent = y->_M_parent;
        if (root == z) root = x;
        else if (z->_M_parent->_M_left == z) z->_M_parent->_M_left = x;
        else z->_M_parent->_M_right = x;
        if (leftmost == z) {
            if (!z->_M_right) leftmost = z->_M_parent;
            else { _Rb_tree_node_base *t = x; while (t->_M_left) t = t->_M_left; leftmost = t; }
        }
        if (rightmost == z) {
            if (!z->_M_left) rightmost = z->_M_parent;
            else { _Rb_tree_node_base *t = x; while (t->_M_right) t = t->_M_right; rightmost = t; }
        }
    }
    if (y->_M_color != _S_red) {
        while (x != root && (!x || x->_M_color == _S_black)) {
            if (x == x_parent->_M_left) {
                _Rb_tree_node_base *w = x_parent->_M_right;
                if (w->_M_color == _S_red) {
                    w->_M_color = _S_black; x_parent->_M_color = _S_red;
                    _Rb_tree_rotate_left(x_parent, root); w = x_parent->_M_right;
                }
                if ((!w->_M_left || w->_M_left->_M_color == _S_black) &&
                    (!w->_M_right || w->_M_right->_M_color == _S_black)) {
                    w->_M_color = _S_red; x = x_parent; x_parent = x_parent->_M_parent;
                } else {
                    if (!w->_M_right || w->_M_right->_M_color == _S_black) {
                        if (w->_M_left) w->_M_left->_M_color = _S_black;
                        w->_M_color = _S_red; _Rb_tree_rotate_right(w, root); w = x_parent->_M_right;
                    }
                    w->_M_color = x_parent->_M_color; x_parent->_M_color = _S_black;
                    if (w->_M_right) w->_M_right->_M_color = _S_black;
                    _Rb_tree_rotate_left(x_parent, root);
                    break;
                }
            } else {
                _Rb_tree_node_base *w = x_parent->_M_left;
                if (w->_M_color == _S_red) {
                    w->_M_color = _S_black; x_parent->_M_color = _S_red;
                    _Rb_tree_rotate_right(x_parent, root); w = x_parent->_M_left;
                }
                if ((!w->_M_right || w->_M_right->_M_color == _S_black) &&
                    (!w->_M_left || w->_M_left->_M_color == _S_black)) {
                    w->_M_color = _S_red; x = x_parent; x_parent = x_parent->_M_parent;
                } else {
                    if (!w->_M_left || w->_M_left->_M_color == _S_black) {
                        if (w->_M_right) w->_M_right->_M_color = _S_black;
                        w->_M_color = _S_red; _Rb_tree_rotate_left(w, root); w = x_parent->_M_left;
                    }
                    w->_M_color = x_parent->_M_color; x_parent->_M_color = _S_black;
                    if (w->_M_left) w->_M_left->_M_color = _S_black;
                    _Rb_tree_rotate_right(x_parent, root);
                    break;
                }
            }
        }
        if (x) x->_M_color = _S_black;
    }
    return y;
}
unsigned int _Rb_tree_black_count(const _Rb_tree_node_base *node, const _Rb_tree_node_base *root) throw() {
    if (!node) return 0;
    unsigned int sum = 0;
    do {
        if (node->_M_color == _S_black) ++sum;
        if (node == root) break;
        node = node->_M_parent;
    } while (true);
    return sum;
}
namespace __detail {
void _List_node_base::_M_hook(_List_node_base *const pos) noexcept {
    _M_next = pos;
    _M_prev = pos->_M_prev;
    pos->_M_prev->_M_next = this;
    pos->_M_prev = this;
}
void _List_node_base::_M_unhook() noexcept {
    _List_node_base *const nxt = _M_next;
    _List_node_base *const prv = _M_prev;
    prv->_M_next = nxt;
    nxt->_M_prev = prv;
}
void _List_node_base::_M_transfer(_List_node_base *const first, _List_node_base *const last) noexcept {
    if (this != last) {
        last->_M_prev->_M_next = this;
        first->_M_prev->_M_next = last;
        _M_prev->_M_next = first;
        _List_node_base *const tmp = _M_prev;
        _M_prev = last->_M_prev;
        last->_M_prev = first->_M_prev;
        first->_M_prev = tmp;
    }
}
void _List_node_base::_M_reverse() noexcept {
    _List_node_base *tmp = this;
    do {
        _List_node_base *n = tmp->_M_next;
        tmp->_M_next = tmp->_M_prev;
        tmp->_M_prev = n;
        tmp = tmp->_M_prev;
    } while (tmp != this);
}
void _List_node_base::swap(_List_node_base &x, _List_node_base &y) noexcept {
    if (x._M_next != &x) {
        if (y._M_next != &y) {
            _List_node_base *tn = x._M_next, *tp = x._M_prev;
            x._M_next = y._M_next; x._M_prev = y._M_prev;
            y._M_next = tn; y._M_prev = tp;
            x._M_next->_M_prev = x._M_prev->_M_next = &x;
            y._M_next->_M_prev = y._M_prev->_M_next = &y;
        } else {
            y._M_next = x._M_next; y._M_prev = x._M_prev;
            y._M_next->_M_prev = y._M_prev->_M_next = &y;
            x._M_next = x._M_prev = &x;
        }
    } else if (y._M_next != &y) {
        x._M_next = y._M_next; x._M_prev = y._M_prev;
        x._M_next->_M_prev = x._M_prev->_M_next = &x;
        y._M_next = y._M_prev = &y;
    }
}
} // namespace __detail
#endif
} // namespace std

extern "C" {
void *__dso_handle = nullptr;
void __cxa_pure_virtual(void) { abort(); }
int  __cxa_atexit(void (*)(void *), void *, void *) { return 0; }
int  __cxa_guard_acquire(uint64_t *g) { return !*reinterpret_cast<volatile char *>(g); }
void __cxa_guard_release(uint64_t *g) { *reinterpret_cast<volatile char *>(g) = 1; }
void __cxa_guard_abort(uint64_t *) {}
int  pthread_mutex_lock(pthread_mutex_t *) { return 0; }
int  pthread_mutex_unlock(pthread_mutex_t *) { return 0; }
} // extern "C"
