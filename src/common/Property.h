#pragma once
// One line for a value that QML reads: the property, its getter and the member
// behind it (m_<name>, empty unless a start value is given last). Write them
// first in the class; after one, the class is `private` until it says otherwise.
//
//     CJ_VALUE(QString, title, titleChanged)
//     CJ_PROPERTY(double, volume, setVolume, volumeChanged, 100.0)

#include <type_traits>

namespace cj {

// How a setter takes its value: numbers and enums as they are, the rest by reference.
template <typename T>
using In = std::conditional_t<std::is_scalar_v<T>, T, const T&>;

} // namespace cj

#define CJ_MEMBER(Type, name, ...)                                            \
public:                                                                       \
    Type name() const { return m_##name; }                                    \
                                                                              \
private:                                                                      \
    Type m_##name{__VA_ARGS__};

// QML reads it; the class sets m_<name> and emits `changed`.
#define CJ_VALUE(Type, name, changed, ...)                                    \
    Q_PROPERTY(Type name READ name NOTIFY changed)                            \
    CJ_MEMBER(Type, name, __VA_ARGS__)

// QML reads it once: it never changes.
#define CJ_CONSTANT(Type, name, ...)                                          \
    Q_PROPERTY(Type name READ name CONSTANT)                                  \
    CJ_MEMBER(Type, name, __VA_ARGS__)

// QML also sets it: the class defines `set`.
#define CJ_PROPERTY(Type, name, set, changed, ...)                            \
    Q_PROPERTY(Type name READ name WRITE set NOTIFY changed)                  \
public:                                                                       \
    void set(cj::In<Type> value);                                             \
    CJ_MEMBER(Type, name, __VA_ARGS__)
