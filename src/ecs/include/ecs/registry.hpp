#pragma once

#include <cassert>
#include <cstdint>
#include <limits>
#include <memory>
#include <tuple>
#include <utility>
#include <vector>

namespace ecs {

// An entity is only an ID. The generation goes up each time a slot is reused, so
// an old handle to a destroyed entity can never refer to its replacement.
struct Entity {
    std::uint32_t index = std::numeric_limits<std::uint32_t>::max();
    std::uint32_t generation = 0;
    friend bool operator==(Entity, Entity) = default;
};

// Stores entities and their components. Each component type has a sparse set:
// components sit side by side in one array (fast to loop over), and a second
// array maps an entity to its place in it (constant-time lookup).
//
// References returned by add/get/find are invalidated by add, remove or destroy.
// Do not add, remove or destroy inside each(): collect entities, then act after.
class Registry {
public:
    Entity create() {
        assert(iterating_ == 0);
        if (!free_.empty()) {
            const std::uint32_t index = free_.back();
            free_.pop_back();
            alive_[index] = true;
            return {index, generations_[index]};
        }
        const auto index = static_cast<std::uint32_t>(generations_.size());
        generations_.push_back(0);
        alive_.push_back(true);
        return {index, 0};
    }

    void destroy(Entity entity) {
        assert(iterating_ == 0);
        if (!alive(entity)) {
            return;
        }
        for (auto& pool : pools_) {
            if (pool) {
                pool->remove(entity.index);
            }
        }
        ++generations_[entity.index];
        alive_[entity.index] = false;
        free_.push_back(entity.index);
    }

    bool alive(Entity entity) const {
        return entity.index < generations_.size() && alive_[entity.index] &&
               generations_[entity.index] == entity.generation;
    }

    std::size_t size() const { return generations_.size() - free_.size(); }

    // Adds a component, replacing any existing one of the same type.
    template <typename T>
    T& add(Entity entity, T component) {
        assert(alive(entity) && iterating_ == 0);
        return pool<T>().set(entity, std::move(component));
    }

    template <typename T>
    void remove(Entity entity) {
        assert(iterating_ == 0);
        if (alive(entity)) {
            pool<T>().remove(entity.index);
        }
    }

    // Null if the entity is dead or lacks the component.
    template <typename T>
    T* find(Entity entity) {
        return alive(entity) ? pool<T>().find(entity.index) : nullptr;
    }
    template <typename T>
    const T* find(Entity entity) const {
        return const_cast<Registry*>(this)->find<T>(entity);
    }

    template <typename T>
    T& get(Entity entity) {
        T* component = find<T>(entity);
        assert(component);
        return *component;
    }

    // Calls f(entity, first, rest...) for every entity that has all the listed
    // components. Loops over First, so list the rarest component first.
    template <typename First, typename... Rest, typename F>
    void each(F&& f) {
        Pool<First>& first = pool<First>();
        // Create missing pools up front so the references below stay valid.
        const std::tuple<Pool<Rest>*...> rest{&pool<Rest>()...};
        const IterationGuard guard(iterating_);
        for (std::size_t i = 0; i < first.dense.size(); ++i) {
            const Entity entity = first.owners[i];
            const std::tuple<Rest*...> found{
                std::get<Pool<Rest>*>(rest)->find(entity.index)...};
            if ((std::get<Rest*>(found) && ...)) {
                f(entity, first.dense[i], *std::get<Rest*>(found)...);
            }
        }
    }
    template <typename First, typename... Rest, typename F>
    void each(F&& f) const {
        const_cast<Registry*>(this)->each<First, Rest...>(
            [&f](Entity e, const First& first, const Rest&... rest) { f(e, first, rest...); });
    }

private:
    static constexpr std::uint32_t missing = std::numeric_limits<std::uint32_t>::max();

    struct PoolBase {
        virtual ~PoolBase() = default;
        virtual void remove(std::uint32_t index) = 0;
    };

    template <typename T>
    struct Pool final : PoolBase {
        std::vector<T> dense;
        std::vector<Entity> owners;          // owners[i] owns dense[i]
        std::vector<std::uint32_t> sparse;   // entity index -> position in dense

        T* find(std::uint32_t index) {
            return index < sparse.size() && sparse[index] != missing ? &dense[sparse[index]]
                                                                     : nullptr;
        }
        T& set(Entity entity, T component) {
            if (T* existing = find(entity.index)) {
                return *existing = std::move(component);
            }
            if (entity.index >= sparse.size()) {
                sparse.resize(entity.index + 1, missing);
            }
            sparse[entity.index] = static_cast<std::uint32_t>(dense.size());
            owners.push_back(entity);
            return dense.emplace_back(std::move(component));
        }
        // Moves the last component into the gap, so the array never has holes.
        void remove(std::uint32_t index) override {
            if (!find(index)) {
                return;
            }
            const std::uint32_t gap = sparse[index];
            const std::uint32_t last = static_cast<std::uint32_t>(dense.size() - 1);
            if (gap != last) {
                dense[gap] = std::move(dense[last]);
                owners[gap] = owners[last];
                sparse[owners[gap].index] = gap;
            }
            dense.pop_back();
            owners.pop_back();
            sparse[index] = missing;
        }
    };

    struct IterationGuard {
        explicit IterationGuard(int& depth) : depth_(depth) { ++depth_; }
        ~IterationGuard() { --depth_; }
        IterationGuard(const IterationGuard&) = delete;
        IterationGuard& operator=(const IterationGuard&) = delete;
        int& depth_;
    };

    static std::size_t next_type_id() {
        static std::size_t next = 0;
        return next++;
    }
    template <typename T>
    static std::size_t type_id() {
        static const std::size_t id = next_type_id();
        return id;
    }

    template <typename T>
    Pool<T>& pool() {
        const std::size_t id = type_id<T>();
        if (id >= pools_.size()) {
            pools_.resize(id + 1);
        }
        if (!pools_[id]) {
            pools_[id] = std::make_unique<Pool<T>>();
        }
        return static_cast<Pool<T>&>(*pools_[id]);
    }

    std::vector<std::uint32_t> generations_;
    std::vector<bool> alive_;
    std::vector<std::uint32_t> free_;
    std::vector<std::unique_ptr<PoolBase>> pools_;
    int iterating_ = 0;
};

}  // namespace ecs
