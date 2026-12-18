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
            data_ = static_cast<T*>(::operator new(sizeof(T) * 2 * count));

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

            ::operator delete(data_);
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
        void grow()
        {
            std::size_t new_cap = capacity_ == 0 ? 1 : capacity_ * 2;
            T* new_data = static_cast<T*>(::operator new(sizeof(T) * new_cap));

            for(std::size_t i=0;i < size_; ++i)
            {
                new (new_data + i) T(std::move(data_[i]));
                data_[i].~T();
            }

            ::operator delete (data_);
            data_ = new_data;
            capacity_ = new_cap;

        }

        T* data_ = nullptr;
        std::size_t size_ = 0;
        std::size_t capacity_ = 0; 

};

}