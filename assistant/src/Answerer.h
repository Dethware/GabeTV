#pragma once

#include "Utterance.h"

#include <functional>

// Decides what to say to an utterance.
class Answerer
{
public:
    virtual ~Answerer() = default;

    // Calls `say` once, now or later, on the caller's thread. Empty: say nothing.
    virtual void answer(const Utterance &utterance, std::function<void(const QString &)> say) = 0;
};

// Repeats what was understood, until an LLM answers.
class EchoAnswerer : public Answerer
{
public:
    void answer(const Utterance &utterance, std::function<void(const QString &)> say) override
    {
        say(utterance.text);
    }
};
