#include <doctest.h>

#include <string>
#include <vector>

#include "ecs/registry.hpp"

namespace {
struct Number {
    int value;
};
struct Label {
    std::string text;
};
}  // namespace

TEST_CASE("components can be added, found and removed") {
    ecs::Registry registry;
    const ecs::Entity entity = registry.create();
    CHECK(registry.find<Number>(entity) == nullptr);
    registry.add(entity, Number{7});
    CHECK(registry.get<Number>(entity).value == 7);
    registry.add(entity, Number{8});
    CHECK(registry.get<Number>(entity).value == 8);
    registry.remove<Number>(entity);
    CHECK(registry.find<Number>(entity) == nullptr);
}

TEST_CASE("an old handle never reaches the entity that reused its slot") {
    ecs::Registry registry;
    const ecs::Entity old = registry.create();
    registry.add(old, Number{1});
    registry.destroy(old);
    const ecs::Entity replacement = registry.create();
    registry.add(replacement, Number{2});
    CHECK(replacement.index == old.index);
    CHECK_FALSE(registry.alive(old));
    CHECK(registry.find<Number>(old) == nullptr);
    registry.destroy(old);  // must do nothing
    CHECK(registry.get<Number>(replacement).value == 2);
}

TEST_CASE("removing from the middle keeps every other component with its owner") {
    ecs::Registry registry;
    std::vector<ecs::Entity> entities;
    for (int i = 0; i < 50; ++i) {
        entities.push_back(registry.create());
        registry.add(entities.back(), Number{i});
        registry.add(entities.back(), Label{std::to_string(i)});
    }
    for (std::size_t i = 0; i < 50; i += 3) {
        registry.destroy(entities[i]);
    }
    for (std::size_t i = 0; i < 50; ++i) {
        CHECK(registry.alive(entities[i]) == (i % 3 != 0));
        if (i % 3 != 0) {
            CHECK(registry.get<Number>(entities[i]).value == static_cast<int>(i));
            CHECK(registry.get<Label>(entities[i]).text == std::to_string(i));
        }
    }
    CHECK(registry.size() == 33);
}

TEST_CASE("each visits only entities that have every listed component") {
    ecs::Registry registry;
    const ecs::Entity both = registry.create();
    registry.add(both, Number{1});
    registry.add(both, Label{"both"});
    registry.add(registry.create(), Number{2});
    registry.add(registry.create(), Label{"label only"});

    int visits = 0;
    registry.each<Number, Label>([&](ecs::Entity entity, Number& number, Label& label) {
        ++visits;
        CHECK(entity == both);
        CHECK(label.text == "both");
        number.value = 10;
    });
    CHECK(visits == 1);
    CHECK(registry.get<Number>(both).value == 10);
}
