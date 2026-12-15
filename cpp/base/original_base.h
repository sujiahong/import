#ifndef _ORIGINAL_BASE_H_
#define _ORIGINAL_BASE_H_

#include <assert.h>
#include <atomic>
#include <climits>
#include <cstdlib>
#include <mutex>
#include <stdexcept>
/////////////////linux错误码/////////////////////
// #define EPERM 1 /* Operation not permitted */
// #define ENOENT 2 /* No such file or directory */
// #define ESRCH 3 /* No such process */
// #define EINTR 4 /* Interrupted system call */
// #define EIO 5 /* I/O error */
// #define ENXIO 6 /* No such device or address */
// #define E2BIG 7 /* Argument list too long */
// #define ENOEXEC 8 /* Exec format error */
// #define EBADF 9 /* Bad file number */
// #define ECHILD 10 /* No child processes */
// #define EAGAIN 11 /* Try again */
// #define ENOMEM 12 /* Out of memory */
// #define EACCES 13 /* Permission denied */
// #define EFAULT 14 /* Bad address */
// #define ENOTBLK 15 /* Block device required */
// #define EBUSY 16 /* Device or resource busy */
// #define EEXIST 17 /* File exists */
// #define EXDEV 18 /* Cross-device link */
// #define ENODEV 19 /* No such device */
// #define ENOTDIR 20 /* Not a directory */
// #define EISDIR 21 /* Is a directory */
// #define EINVAL 22 /* Invalid argument */
// #define ENFILE 23 /* File table overflow */
// #define EMFILE 24 /* Too many open files */
// #define ENOTTY 25 /* Not a typewriter */
// #define ETXTBSY 26 /* Text file busy */
// #define EFBIG 27 /* File too large */
// #define ENOSPC 28 /* No space left on device */
// #define ESPIPE 29 /* Illegal seek */
// #define EROFS 30 /* Read-only file system */
// #define EMLINK 31 /* Too many links */
// #define EPIPE 32 /* Broken pipe */
// #define EDOM 33 /* Math argument out of domain of func */
// #define ERANGE 34 /* Math result not representable */
// #define EDEADLK 35 /* Resource deadlock would occur */
// #define ENAMETOOLONG 36 /* File name too long */
// #define ENOLCK 37 /* No record locks available */
// #define ENOSYS 38 /* Function not implemented */
// #define ENOTEMPTY 39 /* Directory not empty */
// #define ELOOP 40 /* Too many symbolic links encountered */
// #define EWOULDBLOCK EAGAIN /* Operation would block */
// #define ENOMSG 42 /* No message of desired type */
// #define EIDRM 43 /* Identifier removed */
// #define ECHRNG 44 /* Channel number out of range */
// #define EL2NSYNC 45 /* Level 2 not synchronized */
// #define EL3HLT 46 /* Level 3 halted */
// #define EL3RST 47 /* Level 3 reset */
// #define ELNRNG 48 /* Link number out of range */
// #define EUNATCH 49 /* Protocol driver not attached */
// #define ENOCSI 50 /* No CSI structure available */
// #define EL2HLT 51 /* Level 2 halted */
// #define EBADE 52 /* Invalid exchange */
// #define EBADR 53 /* Invalid request descriptor */
// #define EXFULL 54 /* Exchange full */
// #define ENOANO 55 /* No anode */
// #define EBADRQC 56 /* Invalid request code */
// #define EBADSLT 57 /* Invalid slot */
// #define EDEADLOCK EDEADLK
// #define EBFONT 59 /* Bad font file format */
// #define ENOSTR 60 /* Device not a stream */
// #define ENODATA 61 /* No data available */
// #define ETIME 62 /* Timer expired */
// #define ENOSR 63 /* Out of streams resources */
// #define ENONET 64 /* Machine is not on the network */
// #define ENOPKG 65 /* Package not installed */
// #define EREMOTE 66 /* Object is remote */
// #define ENOLINK 67 /* Link has been severed */
// #define EADV 68 /* Advertise error */
// #define ESRMNT 69 /* Srmount error */
// #define ECOMM 70 /* Communication error on send */
// #define EPROTO 71 /* Protocol error */
// #define EMULTIHOP 72 /* Multihop attempted */
// #define EDOTDOT 73 /* RFS specific error */
// #define EBADMSG 74 /* Not a data message */
// #define EOVERFLOW 75 /* Value too large for defined data type */
// #define ENOTUNIQ 76 /* Name not unique on network */
// #define EBADFD 77 /* File descriptor in bad state */
// #define EREMCHG 78 /* Remote address changed */
// #define ELIBACC 79 /* Can not access a needed shared library */
// #define ELIBBAD 80 /* Accessing a corrupted shared library */
// #define ELIBSCN 81 /* .lib section in a.out corrupted */
// #define ELIBMAX 82 /* Attempting to link in too many shared libraries */
// #define ELIBEXEC 83 /* Cannot exec a shared library directly */
// #define EILSEQ 84 /* Illegal byte sequence */
// #define ERESTART 85 /* Interrupted system call should be restarted */
// #define ESTRPIPE 86 /* Streams pipe error */
// #define EUSERS 87 /* Too many users */
// #define ENOTSOCK 88 /* Socket operation on non-socket */
// #define EDESTADDRREQ 89 /* Destination address required */
// #define EMSGSIZE 90 /* Message too long */
// #define EPROTOTYPE 91 /* Protocol wrong type for socket */
// #define ENOPROTOOPT 92 /* Protocol not available */
// #define EPROTONOSUPPORT 93 /* Protocol not supported */
// #define ESOCKTNOSUPPORT 94 /* Socket type not supported */
// #define EOPNOTSUPP 95 /* Operation not supported on transport endpoint */
// #define EPFNOSUPPORT 96 /* Protocol family not supported */
// #define EAFNOSUPPORT 97 /* Address family not supported by protocol */
// #define EADDRINUSE 98 /* Address already in use */
// #define EADDRNOTAVAIL 99 /* Cannot assign requested address */
// #define ENETDOWN 100 /* Network is down */
// #define ENETUNREACH 101 /* Network is unreachable */
// #define ENETRESET 102 /* Network dropped connection because of reset */
// #define ECONNABORTED 103 /* Software caused connection abort */
// #define ECONNRESET 104 /* Connection reset by peer */
// #define ENOBUFS 105 /* No buffer space available */
// #define EISCONN 106 /* Transport endpoint is already connected */
// #define ENOTCONN 107 /* Transport endpoint is not connected */
// #define ESHUTDOWN 108 /* Cannot send after transport endpoint shutdown */
// #define ETOOMANYREFS 109 /* Too many references: cannot splice */
// #define ETIMEDOUT 110 /* Connection timed out */
// #define ECONNREFUSED 111 /* Connection refused */
// #define EHOSTDOWN 112 /* Host is down */
// #define EHOSTUNREACH 113 /* No route to host */
// #define EALREADY 114 /* Operation already in progress */
// #define EINPROGRESS 115 /* Operation now in progress */
// #define ESTALE 116 /* Stale NFS file handle */
// #define EUCLEAN 117 /* Structure needs cleaning */
// #define ENOTNAM 118 /* Not a XENIX named type file */
// #define ENAVAIL 119 /* No XENIX semaphores available */
// #define EISNAM 120 /* Is a named type file */
// #define ENOKEY 126 /* Required key not available */
// #define EKEYEXPIRED 127 /* Key has expired */
// #define EKEYREVOKED 128 /* Key has been revoked */
// #define EKEYREJECTED 129 /* Key was rejected by service */
// #define EOWNERDEAD 130 /* Owner died */
// #define ENOTRECOVERABLE 131 /* State not recoverable */
// #define ERFKILL 132 /* Operation not possible due to RF-kill */
// #define EHWPOISON 133 /* Memory page has hardware error */


namespace su
{
/// @brief 通用接口基类
class Interface
{
public:
    Interface() = default;
    virtual ~Interface() = default;

    Interface(const Interface&) = delete;
    Interface& operator=(const Interface&) = delete;
};

// 在目标类中使用，保留拷贝并禁止从非 const 右值构造或赋值。
// 如需默认构造，请在类中另行声明。
#define SU_COPYABLE_NONMOVABLE(Type)                 \
    Type(const Type&) = default;                     \
    Type& operator=(const Type&) = default;          \
    Type(Type&&) = delete;                           \
    Type& operator=(Type&&) = delete

// 只继承此基类时，派生类仍可能把右值交给拷贝构造或拷贝赋值。
// 需要编译期拒绝移动时，在派生类中直接使用 SU_COPYABLE_NONMOVABLE。
class Nonmovable
{
protected:
    Nonmovable() = default;
    ~Nonmovable() = default;

    SU_COPYABLE_NONMOVABLE(Nonmovable);
};

////继承，实现类不可拷贝，可移动基类
class Noncopyable
{
protected:
    Noncopyable(){};
    ~Noncopyable(){};

    Noncopyable(const Noncopyable&) = delete;
    Noncopyable& operator=(const Noncopyable&) = delete;

    Noncopyable(Noncopyable&&) = default;
    Noncopyable& operator=(Noncopyable&&) = default;
};

class Copyable
{
protected:
    Copyable(){};
    ~Copyable(){};
};

// 派生类需将构造和析构设为私有，并声明 friend class su::OnlyOneInstance<派生类名>。
template<typename T>
class OnlyOneInstance
{
public:
    static T& Instance()
    {
        // C++11 保证首次初始化的线程安全，实例的读写同步由 T 负责。
        static T instance;
        return instance;
    }

    OnlyOneInstance(const OnlyOneInstance&) = delete;
    OnlyOneInstance& operator=(const OnlyOneInstance&) = delete;
    OnlyOneInstance(OnlyOneInstance&&) = delete;
    OnlyOneInstance& operator=(OnlyOneInstance&&) = delete;

protected:
    OnlyOneInstance() = default;
    virtual ~OnlyOneInstance() = default;
};

// 堆上创建的单例。派生类将构造和析构设为私有，并声明 Singleton<T> 为友元。
template<typename T>
class Singleton : public Noncopyable
{
public:
    static T& Instance()
    {
        // 初始化抛出异常时，后续调用可以重试。
        static std::once_flag once;
        std::call_once(once, &Singleton::init);
        if (!m_value_)
            throw std::logic_error("Singleton accessed after destruction");
        return *m_value_;
    }

    Singleton(const Singleton&) = delete;
    Singleton& operator=(const Singleton&) = delete;
    Singleton(Singleton&&) = delete;
    Singleton& operator=(Singleton&&) = delete;

protected:
    Singleton() = default;
    ~Singleton() = default;

private:
    static void init()
    {
        T* instance = new T();
        if (std::atexit(&Singleton::destroy) != 0)
        {
            delete instance;
            throw std::runtime_error("Failed to register singleton cleanup");
        }
        m_value_ = instance;
    }

    static void destroy()
    {
        T* instance = m_value_;
        m_value_ = nullptr;
        delete instance;
    }

    static T* m_value_;
};

template<typename T>
T* Singleton<T>::m_value_ = nullptr;


// 侵入式引用计数。堆对象初始计数为 0，交给 IntrusivePtr 时自动加 1。
// 手动使用时，每个持有者都要配对调用 AddRef 和 Release。
class RefCounted : public Noncopyable
{
public:
    void AddRef()
    {
        add_ref();
    }

    void Release()
    {
        reduce_ref();
    }

    int GetRefCount() const
    {
        return ref_count_.load(std::memory_order_acquire);
    }

    // 兼容 IntrusivePtr 和 BaseRef 的接口，返回本次操作后的计数。
    int add_ref()
    {
        int count = ref_count_.load(std::memory_order_relaxed);
        do
        {
            if (count == INT_MAX)
                throw std::overflow_error("Reference count overflow");
        } while (!ref_count_.compare_exchange_weak(count, count + 1, std::memory_order_relaxed));
        return count + 1;
    }

    int reduce_ref()
    {
        int count = ref_count_.load(std::memory_order_relaxed);
        do
        {
            if (count == 0)
                throw std::logic_error("Release requires an owned reference");
        } while (!ref_count_.compare_exchange_weak(count, count - 1,
                                                  std::memory_order_acq_rel,
                                                  std::memory_order_relaxed));

        // 只有成功将计数从 1 改为 0 的线程负责销毁对象。
        if (count == 1)
            delete this;
        return count - 1;
    }

    int get_ref_count() const
    {
        return GetRefCount();
    }

protected:
    RefCounted() = default;
    virtual ~RefCounted() = default;

private:
    std::atomic<int> ref_count_{0};
};

}


#endif
