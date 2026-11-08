#pragma once

#include <cstdint>

namespace md {

enum class EventType {
    Activate,
    Selection
};

class Event {
public:
    virtual ~Event() = default;

    EventType type() const { return type_; }
    uint64_t sequence() const { return sequence_; }
    uint64_t documentGeneration() const { return documentGeneration_; }

protected:
    Event(EventType type, uint64_t sequence, uint64_t documentGeneration) : type_(type), sequence_(sequence), documentGeneration_(documentGeneration) {}

private:
    EventType type_;
    uint64_t sequence_ = 0;
    uint64_t documentGeneration_ = 0;
};

} // namespace md
