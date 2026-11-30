#pragma once
// Canal de comunicacao entre as instancias do plugin dentro do mesmo processo
// (o FL Studio carrega os VST3 no mesmo processo, a menos que o plugin seja "bridged").
// Tudo e lock-free: slots fixos com atomics.

#include <atomic>
#include <array>
#include <algorithm>

namespace amu
{

struct BusSlot
{
    std::atomic<int>   inUse { 0 };
    std::atomic<int>   role { 0 };
    std::atomic<int>   isMaster { 0 };
    std::atomic<float> kickEnv { 0.0f };    // 0..1 atividade do kick (banda grave)
    std::atomic<float> vocalEnv { 0.0f };   // 0..1 atividade do vocal
};

class SharedBus
{
public:
    static constexpr int maxSlots = 128;

    static SharedBus& get()
    {
        static SharedBus bus;
        return bus;
    }

    int acquire()
    {
        for (int i = 0; i < maxSlots; ++i)
        {
            int expected = 0;
            if (slots[(size_t) i].inUse.compare_exchange_strong (expected, 1))
            {
                slots[(size_t) i].kickEnv = 0.0f;
                slots[(size_t) i].vocalEnv = 0.0f;
                slots[(size_t) i].isMaster = 0;
                slots[(size_t) i].role = 0;
                return i;
            }
        }
        return -1;
    }

    void release (int i)
    {
        if (i < 0) return;
        slots[(size_t) i].kickEnv = 0.0f;
        slots[(size_t) i].vocalEnv = 0.0f;
        slots[(size_t) i].isMaster = 0;
        slots[(size_t) i].inUse = 0;
    }

    BusSlot& slot (int i) { return slots[(size_t) i]; }

    float maxKickEnv (int self) const
    {
        float m = 0.0f;
        for (int i = 0; i < maxSlots; ++i)
            if (i != self && slots[(size_t) i].inUse.load (std::memory_order_relaxed))
                m = std::max (m, slots[(size_t) i].kickEnv.load (std::memory_order_relaxed));
        return m;
    }

    float maxVocalEnv (int self) const
    {
        float m = 0.0f;
        for (int i = 0; i < maxSlots; ++i)
            if (i != self && slots[(size_t) i].inUse.load (std::memory_order_relaxed))
                m = std::max (m, slots[(size_t) i].vocalEnv.load (std::memory_order_relaxed));
        return m;
    }

    int countInstances() const
    {
        int n = 0;
        for (int i = 0; i < maxSlots; ++i) n += slots[(size_t) i].inUse.load (std::memory_order_relaxed);
        return n;
    }

    // Aprendizado global: um clique em "Aprender" em qualquer instancia liga/desliga todas
    std::atomic<int> learning { 0 };
    std::atomic<int> learnGeneration { 0 };

    // Genero escolhido no Master (as faixas com "Seguir Master" usam este)
    std::atomic<int> masterGenre { 1 };

private:
    SharedBus() = default;
    std::array<BusSlot, maxSlots> slots;
};

} // namespace amu
