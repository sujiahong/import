////////侵入式智能指针

#ifndef INTRUSIVE_PTR_H
#define INTRUSIVE_PTR_H

#include <cstddef>
#include <utility>
#include "original_base.h"

///跨线程传递时，才允许值传递 shared_ptr（因为要延长生命周期）。
//同一线程内的函数调用，一律传递 const shared_ptr<T>& 或裸指针 T*。

namespace su {
class BaseRef : public RefCounted
{
public:
    BaseRef() = default;
    ~BaseRef() override = default;

    // 保留旧类的拷贝能力。新对象从 0 开始，赋值保留目标对象自己的计数。
    BaseRef(const BaseRef&) : RefCounted() {}
    BaseRef& operator=(const BaseRef&) { return *this; }
};

/// @brief 侵入式智能指针   管理原始指针 
template <class T>
class IntrusivePtr 
{
public:
    typedef IntrusivePtr<T> SelfType;
    typedef T ElementType;
private:
    ElementType* ptr_;
public:
    inline IntrusivePtr():ptr_(NULL)
    {}
    ~IntrusivePtr()
    {
        if (ptr_)
        {
            ptr_->reduce_ref();
            ptr_ = NULL;
        }
    }
    inline IntrusivePtr(const IntrusivePtr& right)
    {
        ptr_ = right.ptr_;
        if (ptr_)
        {
            ptr_->add_ref();
        }
    }
    inline IntrusivePtr(ElementType* tmp_ptr)
    {
        ptr_ = tmp_ptr;
        if (ptr_)
        {
            ptr_->add_ref();
        }
    }
    
    // 从派生类指针构造基类智能指针
    template <typename Q>
    inline IntrusivePtr(const IntrusivePtr<Q>& right)
    {
        ptr_ = dynamic_cast<ElementType*>(right.get());
        if (ptr_)
        {
            ptr_->add_ref();
        }
    }
    
    // 从派生类指针移动构造基类智能指针
    template <typename Q>
    inline IntrusivePtr(IntrusivePtr<Q>&& right) noexcept
        : ptr_(dynamic_cast<ElementType*>(right.get()))
    {
        if (ptr_)
            right.release();
    }

    // 先取得新引用，再由临时指针释放旧引用，兼容自赋值和指向同一对象的裸指针。
    inline IntrusivePtr& operator=(const IntrusivePtr& right)
    {
        IntrusivePtr(right).swap(*this);
        return *this;
    }
    inline IntrusivePtr& operator= (ElementType* tmp_ptr)
    {
        IntrusivePtr(tmp_ptr).swap(*this);
        return *this;
    }
    
    // 从派生类智能指针赋值给基类智能指针
    template <typename Q>
    inline IntrusivePtr& operator=(const IntrusivePtr<Q>& right)
    {
        IntrusivePtr(right).swap(*this);
        return *this;
    }
    
    // 从派生类智能指针移动赋值给基类智能指针
    template <typename Q>
    inline IntrusivePtr& operator=(IntrusivePtr<Q>&& right) noexcept
    {
        IntrusivePtr(std::move(right)).swap(*this);
        return *this;
    }
    
    // 移动构造函数
    inline IntrusivePtr(IntrusivePtr&& right) noexcept
    {
        ptr_ = right.ptr_;
        right.ptr_ = NULL;
    }
    
    // 移动赋值运算符
    inline IntrusivePtr& operator=(IntrusivePtr&& right) noexcept
    {
        IntrusivePtr(std::move(right)).swap(*this);
        return *this;
    }
    template <typename Q>
    inline const Q* convert_to() const
    {
        if (ptr_)
            return dynamic_cast<const Q*>(ptr_);
        else
            return NULL;
    }
    
    template <typename Q>
    inline Q* convert_to()
    {
        if (ptr_)
            return dynamic_cast<Q*>(ptr_);
        else
            return NULL;
    }
    ///////指针运算相关
    inline bool operator== (const IntrusivePtr& right) const
    {
        return (ptr_ == right.ptr_);
    }
    inline bool operator!= (const IntrusivePtr& right) const
    {
        return (ptr_ != right.ptr_);
    }
    inline bool operator< (const IntrusivePtr& right) const
    {
        return (ptr_ < right.ptr_);
    }
    inline bool operator== (ElementType* tmp_ptr) const 
    {
        return (ptr_ == tmp_ptr);
    }
    inline bool operator!= (ElementType* tmp_ptr) const
    {
        return (ptr_ != tmp_ptr);
    }
    inline bool operator< (ElementType* tmp_ptr) const
    {
        return (ptr_ < tmp_ptr);
    }
    inline bool operator== (const ElementType* tmp_ptr) const 
    {
        return (ptr_ == tmp_ptr);
    }
    inline bool operator!= (const ElementType* tmp_ptr) const
    {
        return (ptr_ != tmp_ptr);
    }
    inline bool operator< (const ElementType* tmp_ptr) const
    {
        return (ptr_ < tmp_ptr);
    }
    // 添加其他比较运算符
    inline bool operator<= (const IntrusivePtr& right) const
    {
        return (ptr_ <= right.ptr_);
    }
    inline bool operator> (const IntrusivePtr& right) const
    {
        return (ptr_ > right.ptr_);
    }
    inline bool operator>= (const IntrusivePtr& right) const
    {
        return (ptr_ >= right.ptr_);
    }

    inline bool operator! () const
    {
        return (ptr_ == NULL);
    }
    inline ElementType* operator-> () const
    {
        return ptr_;
    }
    inline ElementType& operator* () const 
    {
        return *ptr_;
    }
    explicit inline operator bool () const ///类型转换
    {
        return (ptr_ != NULL);
    }
    explicit inline operator ElementType& () const ////类型转换
    {
        return *ptr_;
    }
    explicit inline operator ElementType* () const ////类型转换
    {
        return ptr_;
    }
    inline ElementType* get() const
    {
        return ptr_;
    }
    
    // 释放指针所有权
    inline ElementType* release()
    {
        ElementType* temp = ptr_;
        ptr_ = NULL;
        return temp;
    }
    
    // 交换两个智能指针
    inline void swap(IntrusivePtr& other)
    {
        ElementType* temp = ptr_;
        ptr_ = other.ptr_;
        other.ptr_ = temp;
    }
    
    // 获取引用计数
    inline int use_count() const
    {
        if (ptr_)
        {
            return ptr_->get_ref_count();
        }
        return 0;
    }
};

// 全局swap辅助函数
template <class T>
inline void swap(IntrusivePtr<T>& lhs, IntrusivePtr<T>& rhs)
{
    lhs.swap(rhs);
}

// 辅助函数：创建侵入式智能指针
template <class T, typename... Args>
inline IntrusivePtr<T> make_intrusive(Args&&... args)
{
    return IntrusivePtr<T>(new T(std::forward<Args>(args)...));
}

}
#endif
