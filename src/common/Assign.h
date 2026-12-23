#pragma once
// The first half of every setter: is this a new value? If so, keep it.

namespace cj {

// True when `field` was something else; it is now `value`.
template <typename T, typename Value = T>
bool assign(T& field, const Value& value)
{
    if (field == value)
        return false;
    field = value;
    return true;
}

} // namespace cj
