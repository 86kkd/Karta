/**
 * @file core/linked_list.h
 * @brief Node-based doubly-linked list primitives.
 *
 * Provides a lightweight `List` container with `ListNode` handles used by
 * lane/stack/window model code to store ordered collections with manual splice
 * and adjacency operations.
 */
#pragma once

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <utility>

namespace KartaCore {

template<typename T> class List;

template<typename T>
class ListNode {
public:
    ListNode() = default;
    ListNode(T data) : m_data(std::move(data)) {}
    ~ListNode() = default;

    //const T &operator*() const { return m_data; }
    T &data() { return m_data; }
    const T &data() const { return m_data; }
    ListNode *next() const { return m_next; }
    ListNode *prev() const { return m_prev; }

private:
    friend class List<T>;
    ListNode *m_prev = nullptr;
    ListNode *m_next = nullptr;
    T m_data{};
};

template<typename T>
class List {
public:
    List() = default;
    List(const List &) = delete;
    List &operator=(const List &) = delete;
    List(List &&other) noexcept
        : m_size(std::exchange(other.m_size, 0)),
          m_first(std::exchange(other.m_first, nullptr)),
          m_last(std::exchange(other.m_last, nullptr)) {}
    List &operator=(List &&other) noexcept {
        if (this == &other)
            return *this;

        clear();
        m_size = std::exchange(other.m_size, 0);
        m_first = std::exchange(other.m_first, nullptr);
        m_last = std::exchange(other.m_last, nullptr);
        return *this;
    }
    ~List() {
        clear();
    }
    void clear() {
        auto node = std::exchange(m_last, nullptr);
        m_first = nullptr;
        m_size = 0;
        while (node) {
            auto prev = node->prev();
            delete node;
            node = prev;
        }
    }

    ListNode<T> *first() const { return m_first; }
    ListNode<T> *last() const { return m_last; }

    size_t size() const { return m_size; }
    bool empty() const { return m_size == 0; }

    void push_back(T value) {
        emplace_after(m_last, std::move(value));
    }
    void push_front(T value) {
        emplace_before(m_first, std::move(value));
    }

    void pop_back() {
        if (m_size > 0)
            erase(m_last);
    }
    void pop_front() {
        if (m_size > 0)
            erase(m_first);
    }

    void insert_before(ListNode<T> *it, T value) {
        emplace_before(it, std::move(value));
    }
    void insert_after(ListNode<T> *it, T value) {
        emplace_after(it, std::move(value));
    }

    ListNode<T> *emplace_after(ListNode<T> *it, T value) {
        if (!it && m_size > 0)
            it = m_last;

        auto next = new ListNode<T>(std::move(value));
        if (it == m_last) {
            m_last = next;
            if (m_size == 0)
                m_first = next;
        }
        if (it) {
            next->m_next = it->m_next;
            next->m_prev = it;
            it->m_next = next;
            if (next->m_next != nullptr) {
                next->m_next->m_prev = next;
            }
        }
        ++m_size;
        return next;
    }

    ListNode<T> *emplace_before(ListNode<T> *it, T value) {
        if (!it && m_size > 0)
            it = m_first;

        auto prev = new ListNode<T>(std::move(value));
        if (it == m_first) {
            m_first = prev;
            if (m_size == 0)
                m_last = prev;
        }
        if (it) {
            prev->m_next = it;
            prev->m_prev = it->m_prev;
            it->m_prev = prev;
            if (prev->m_prev != nullptr) {
                prev->m_prev->m_next = prev;
            }
        }
        ++m_size;
        return prev;
    }

    void erase(ListNode<T> *it) {
        if (!it)
            return;

        if (it->m_prev != nullptr) {
            it->m_prev->m_next = it->m_next;
        } else {
            m_first = it->m_next;
        }
        if (it->m_next != nullptr) {
            it->m_next->m_prev = it->m_prev;
        } else {
            m_last = it->m_prev;
        }
        it->m_prev = nullptr;
        it->m_next = nullptr;
        if (m_size > 0)
            --m_size;
        delete it;
    }

    T extract(ListNode<T> *it) {
        if (!it)
            return T{};

        T value = std::move(it->m_data);
        erase(it);
        return value;
    }

    // Swap stored payloads without mutating the caller's node pointers.
    static void swap_data(ListNode<T> *a, ListNode<T> *b) {
        if (!a || !b || a == b)
            return;
        std::swap(a->m_data, b->m_data);
    }

    template <bool IsConst>
    class Iterator {
    public:
        using iterator_category = std::forward_iterator_tag;
        using difference_type = std::ptrdiff_t;
        using value_type = T;
        using reference = std::conditional_t<IsConst, const T &, T &>;
        using pointer = std::conditional_t<IsConst, const T *, T *>;
        using NodePtr = std::conditional_t<IsConst, const ListNode<T> *, ListNode<T> *>;

        constexpr explicit Iterator(NodePtr node = nullptr) : m_node(node) {}
        reference operator*() const { return m_node->data(); }
        pointer operator->() const { return &m_node->data(); }
        Iterator &operator++() {
            m_node = m_node ? m_node->next() : nullptr;
            return *this;
        }
        Iterator operator++(int) {
            auto copy = *this;
            ++(*this);
            return copy;
        }
        bool operator==(const Iterator &other) const = default;

    private:
        NodePtr m_node = nullptr;
    };

    using iterator = Iterator<false>;
    using const_iterator = Iterator<true>;

    iterator begin() { return iterator(m_first); }
    iterator end() { return iterator(nullptr); }
    const_iterator begin() const { return const_iterator(m_first); }
    const_iterator end() const { return const_iterator(nullptr); }
    const_iterator cbegin() const { return const_iterator(m_first); }
    const_iterator cend() const { return const_iterator(nullptr); }

    void move_before(ListNode<T> *dst, ListNode<T> *src) {
        if (src == dst || src == nullptr || dst == nullptr)
            return;
        if (src->m_prev != nullptr) {
            src->m_prev->m_next = src->m_next;
        } else {
            m_first = src->m_next;
        }
        if (src->m_next != nullptr) {
            src->m_next->m_prev = src->m_prev;
        } else {
            m_last = src->m_prev;
        }
        src->m_prev = dst->m_prev;
        if (dst->m_prev != nullptr) {
            dst->m_prev->m_next = src;
        } else {
            m_first = src;
        }
        src->m_next = dst;
        dst->m_prev = src;
    }

    void move_after(ListNode<T> *dst, ListNode<T> *src) {
        if (src == dst || src == nullptr || dst == nullptr)
            return;
        if (src->m_prev != nullptr) {
            src->m_prev->m_next = src->m_next;
        } else {
            m_first = src->m_next;
        }
        if (src->m_next != nullptr) {
            src->m_next->m_prev = src->m_prev;
        } else {
            m_last = src->m_prev;
        }
        src->m_prev = dst;
        if (dst->m_next != nullptr) {
            dst->m_next->m_prev = src;
        } else {
            m_last = src;
        }
        src->m_next = dst->m_next;
        dst->m_next = src;
    }

private:
    size_t m_size = 0;
    ListNode<T> *m_first = nullptr;
    ListNode<T> *m_last = nullptr;
};

} // namespace KartaCore
