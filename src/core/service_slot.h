/**
 * @file core/service_slot.h
 * @brief Lightweight injectable runtime service holder with explicit reset.
 *
 * Replaces immortal function-local singletons so plugin shutdown can destroy
 * services in deterministic order and tests can substitute isolated instances
 * with RAII cleanup.
 */
#pragma once

#include <memory>
#include <utility>

namespace KartaCore {

template <typename T>
class ServiceSlot {
  public:
    class ScopedOverride {
      public:
        ScopedOverride() = default;

        ScopedOverride(ServiceSlot& slot, T* replacement)
            : slot_(&slot), replacement_(replacement), prev_(slot.topOverride_) {
            if (prev_)
                prev_->next_ = this;
            slot.topOverride_ = this;
            slot.override_ = replacement_;
        }

        ScopedOverride(const ScopedOverride&) = delete;
        ScopedOverride& operator=(const ScopedOverride&) = delete;

        ScopedOverride(ScopedOverride&& other) noexcept
            : slot_(std::exchange(other.slot_, nullptr)),
              replacement_(std::exchange(other.replacement_, nullptr)),
              prev_(std::exchange(other.prev_, nullptr)),
              next_(std::exchange(other.next_, nullptr)) {
            relinkAfterMove(&other);
        }

        ScopedOverride& operator=(ScopedOverride&& other) noexcept {
            if (this == &other)
                return *this;
            restore();
            slot_ = std::exchange(other.slot_, nullptr);
            replacement_ = std::exchange(other.replacement_, nullptr);
            prev_ = std::exchange(other.prev_, nullptr);
            next_ = std::exchange(other.next_, nullptr);
            relinkAfterMove(&other);
            return *this;
        }

        ~ScopedOverride() {
            restore();
        }

      private:
        friend class ServiceSlot;

        void relinkAfterMove(const ScopedOverride* previousAddress) noexcept {
            if (prev_)
                prev_->next_ = this;
            if (next_)
                next_->prev_ = this;
            if (slot_ && slot_->topOverride_ == previousAddress)
                slot_->topOverride_ = this;
        }

        void restore() noexcept {
            if (!slot_)
                return;
            if (prev_)
                prev_->next_ = next_;
            if (next_)
                next_->prev_ = prev_;
            if (slot_->topOverride_ == this)
                slot_->topOverride_ = prev_;
            slot_->override_ = slot_->topOverride_ ? slot_->topOverride_->replacement_ : nullptr;
            slot_ = nullptr;
            replacement_ = nullptr;
            prev_ = nullptr;
            next_ = nullptr;
        }

        ServiceSlot*    slot_ = nullptr;
        T*              replacement_ = nullptr;
        ScopedOverride* prev_ = nullptr;
        ScopedOverride* next_ = nullptr;
    };

    ServiceSlot() = default;
    ServiceSlot(const ServiceSlot&) = delete;
    ServiceSlot& operator=(const ServiceSlot&) = delete;
    ServiceSlot(ServiceSlot&&) = delete;
    ServiceSlot& operator=(ServiceSlot&&) = delete;
    ~ServiceSlot() {
        detachOverrides();
    }

    T& get() {
        if (override_)
            return *override_;
        if (!owned_)
            owned_ = std::make_unique<T>();
        return *owned_;
    }

    bool hasOwnedInstance() const {
        return static_cast<bool>(owned_);
    }

    bool hasInstance() const {
        return override_ != nullptr || static_cast<bool>(owned_);
    }

    void reset() {
        detachOverrides();
        owned_.reset();
    }

    [[nodiscard]] ScopedOverride overrideWith(T& replacement) {
        return ScopedOverride(*this, &replacement);
    }

  private:
    void detachOverrides() noexcept {
        for (auto* node = topOverride_; node != nullptr;) {
            auto* prev = node->prev_;
            node->slot_ = nullptr;
            node->replacement_ = nullptr;
            node->prev_ = nullptr;
            node->next_ = nullptr;
            node = prev;
        }
        topOverride_ = nullptr;
        override_ = nullptr;
    }

    std::unique_ptr<T> owned_;
    T*                 override_ = nullptr;
    ScopedOverride*    topOverride_ = nullptr;
};

} // namespace KartaCore
