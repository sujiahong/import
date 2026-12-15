/*
除 dlh_is_correlation 外，调用方需保证传入的指针有效且非空。
*/

#ifndef __LIST_HEAD_H__
#define __LIST_HEAD_H__

struct _single_list_link
{
    _single_list_link* next_ptr = nullptr;
};

inline void slh_push(_single_list_link* a_root, _single_list_link* a_node)
{
    _single_list_link* tmp_ptr = a_root->next_ptr;
    a_root->next_ptr = a_node;
    a_node->next_ptr = tmp_ptr;
}

inline _single_list_link* slh_pop(_single_list_link* a_root)
{
    _single_list_link* node = a_root->next_ptr;
    if (node)
    {
        // 先更新链表头，再断开弹出节点与剩余链表的连接。
        a_root->next_ptr = node->next_ptr;
        node->next_ptr = nullptr;
    }
    return node;
}

struct _double_list_link
{
    _double_list_link* prev_ptr;
    _double_list_link* next_ptr;
};

// 清空双向链表的两个指针，传入的表达式只求值一次。
inline void INIT_HEAD(_double_list_link* ptr)
{
    ptr->prev_ptr = nullptr;
    ptr->next_ptr = nullptr;
}

inline bool dlh_is_empty(const _double_list_link* a_root)
{
    return a_root->prev_ptr == nullptr && a_root->next_ptr == nullptr;
}

inline void dlh_left_push(_double_list_link* a_root, _double_list_link* a_node)
{
    if (a_root->prev_ptr)
    {
        a_root->prev_ptr->prev_ptr = a_node;
        a_node->next_ptr = a_root->prev_ptr;
        a_root->prev_ptr = a_node;
        a_node->prev_ptr = 0;
    }
    else
    {
        a_root->prev_ptr = a_node;
        a_root->next_ptr = a_node;
        a_node->prev_ptr = 0;
        a_node->next_ptr = 0;
    }
}

inline _double_list_link* dlh_left_pop(_double_list_link* a_root)
{
    _double_list_link* tmp_ptr = a_root->prev_ptr;
    if (tmp_ptr)
    {
        if (tmp_ptr->next_ptr)
        {
            a_root->prev_ptr = tmp_ptr->next_ptr;
            a_root->prev_ptr->prev_ptr = 0;
            tmp_ptr->next_ptr = 0;
        }
        else
        {
            a_root->prev_ptr = 0;
            a_root->next_ptr = 0;
        }
    }
    return tmp_ptr;
}

inline void dlh_left_insert(_double_list_link* a_root, _double_list_link* a_right_node, _double_list_link* a_node)
{
    if (a_right_node->prev_ptr)
        a_right_node->prev_ptr->next_ptr = a_node;
    else
        a_root->prev_ptr = a_node;
    a_node->prev_ptr = a_right_node->prev_ptr;
    a_node->next_ptr = a_right_node;
    a_right_node->prev_ptr = a_node;
}

inline void dlh_right_push(_double_list_link* a_root, _double_list_link* a_node)
{
    if (a_root->next_ptr)
    {
        a_root->next_ptr->next_ptr = a_node;
        a_node->prev_ptr = a_root->next_ptr;
        a_root->next_ptr = a_node;
        a_node->next_ptr = 0;
    }
    else
    {
        a_root->prev_ptr = a_node;
        a_root->next_ptr = a_node;
        a_node->prev_ptr = 0;
        a_node->next_ptr = 0;
    }
}

inline _double_list_link* dlh_right_pop(_double_list_link* a_root)
{
    _double_list_link* tmp_ptr = a_root->next_ptr;
    if (tmp_ptr)
    {
        if (tmp_ptr->prev_ptr)
        {
            a_root->next_ptr = tmp_ptr->prev_ptr;
            a_root->next_ptr->next_ptr = 0;
            tmp_ptr->prev_ptr = 0;
        }
        else
        {
            a_root->prev_ptr = 0;
            a_root->next_ptr = 0;
        }
    }
    return tmp_ptr;
}

inline void dlh_right_insert(_double_list_link* a_root, _double_list_link* a_left_node, _double_list_link* a_node)
{
    if (a_left_node->next_ptr)
        a_left_node->next_ptr->prev_ptr = a_node;
    else
        a_root->next_ptr = a_node;
    a_node->prev_ptr = a_left_node;
    a_node->next_ptr = a_left_node->next_ptr;
    a_left_node->next_ptr = a_node;
}

inline void dlh_remove(_double_list_link* a_root, _double_list_link* a_node)
{
    // 已摘下的节点和链表中唯一的节点都没有前驱、后继。
    // 只有后者仍由根节点指向，重复删除已摘下的节点时直接返回。
    if (!a_node->prev_ptr && !a_node->next_ptr && a_root->prev_ptr != a_node)
        return;

    if (a_node->prev_ptr)
        a_node->prev_ptr->next_ptr = a_node->next_ptr;
    else
        a_root->prev_ptr = a_node->next_ptr;
    if (a_node->next_ptr)
        a_node->next_ptr->prev_ptr = a_node->prev_ptr;
    else
        a_root->next_ptr = a_node->prev_ptr;
    INIT_HEAD(a_node);
}

// 判断节点是否属于指定的双向链表。首尾节点可直接判断，其他节点最坏需要 O(n)。
inline bool dlh_is_correlation(const _double_list_link* a_root, const _double_list_link* a_node)
{
    if (!a_root || !a_node || a_root == a_node || !a_root->prev_ptr)
        return false;

    // 根节点的 prev_ptr 和 next_ptr 分别指向首节点和尾节点。
    if (a_node == a_root->prev_ptr || a_node == a_root->next_ptr)
        return true;

    // 副本也可能指向原节点的前驱。沿目标链表查找，只有节点地址相同才算命中。
    for (const auto* current = a_root->prev_ptr->next_ptr; current; current = current->next_ptr)
    {
        if (current == a_node)
            return true;
    }
    return false;
}



#endif
