// src/ds/vector.hpp

#pragma once
#include <cstddef>   // for std::size_t
#include <new>
#include <utility>

namespace lang::ds {

template <typename T>
class Vector {
    public:
        // Constructors, destructor, and assignment operators
        Vector() = default;

        explicit Vector(std::size_t count)
        {
            size_ = count;
            capacity_ = 2*count;

            // Allocate memory for the elements
            data_ = allocate(capacity_);

            for(std::size_t i = 0; i < count; ++i)
            {
                new (data_ + i) T();
            }
        }

        ~Vector()
        {
            for (std::size_t i = 0; i < size_; ++i)
            {
                data_[i].~T();
            }

            deallocate(data_);
        }


        Vector(const Vector& other);
        Vector& operator=(const Vector& other);
        Vector(Vector&& other) noexcept;
        Vector& operator=(Vector&& other) noexcept;

        T& operator[](std::size_t i);
        const T& operator[](std::size_t i) const;
        T& at(std::size_t i);

        T& front()
        {
            return data_[0];
        }

        T& back()
        {
            return data_[size_ - 1];
        }

        T* data() noexcept { return data_;}

        std::size_t size() const noexcept{
            return size_;
        }

        std::size_t capacity() const noexcept{
            return capacity_;
        }

        bool empty() const noexcept{
            return size_ == 0;
        }

        void push_back(const T& value)
        {
            if(size_ == capacity_)
            {
                grow();
            }
            new (data_ + size_) T(value);
            ++size_;
        }

    private:
        // True when T needs stricter alignment than plain ::operator new gives.
        // Such types must use the align_val_t overloads of new AND delete.
        static constexpr bool over_aligned =
            alignof(T) > __STDCPP_DEFAULT_NEW_ALIGNMENT__;

        // Every allocation in this class goes through allocate(), and every
        // free through deallocate(), so the new/delete forms always match.
        static T* allocate(std::size_t n)
        {
            if constexpr (over_aligned) {
                return static_cast<T*>(
                    ::operator new(sizeof(T) * n, std::align_val_t{alignof(T)}));
            } else {
                return static_cast<T*>(::operator new(sizeof(T) * n));
            }
        }

        static void deallocate(T* p) noexcept
        {
            if constexpr (over_aligned) {
                ::operator delete(p, std::align_val_t{alignof(T)});
            } else {
                ::operator delete(p);
            }
        }

        // Doubles the allocated capacity to guarantee amortized O(1) push_back
        void grow()
        {
            std::size_t new_cap = capacity_ == 0 ? 1 : capacity_ * 2;

            // Allocate raw, uninitialized memory so we don't default-construct
            // unused elements (which avoids unnecessary overhead and doesn't
            // require T to be default-constructible).
            T* new_data = allocate(new_cap);
            std::size_t good_allocs = 0;
            
            try {
                for(std::size_t i=0;i < size_; ++i)
                {
                    // Placement-new constructs elements directly into the raw memory
                    new (new_data + i) T(std::move_if_noexcept(data_[i]));
                    ++good_allocs;
                    
                }
            }
            catch(...) {

                // A constructor threw partway through. Destroy the elements we already built
                // in new_data, free the new buffer, and rethrow. data_, size_, and capacity_
                // were never touched, so the vector is left exactly as it was.

                for (std::size_t i=0;i<good_allocs; ++i)
                {
                    new_data[i].~T();
                }
                deallocate(new_data);
                throw;
            }

            for(std::size_t i=0;i < size_; ++i)
            {
                // Explicitly destroy the moved-from object since we are freeing
                // raw memory rather than using 'delete[]'.
                data_[i].~T();
            }

            // Free the old raw buffer without invoking destructors a second time
            deallocate(data_);
            data_ = new_data;
            capacity_ = new_cap;

        }

        T* data_ = nullptr;
        std::size_t size_ = 0;
        std::size_t capacity_ = 0;

};

}
