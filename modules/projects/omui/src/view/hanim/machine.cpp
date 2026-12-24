// omui.hanim:machine — signals driving an animation state machine (machine.cppm).
module omui.hanim;

import std;

namespace omui::animation {

void MachineSignals::wrote(bool held, std::string why) {
    if (!held) refused_ = std::move(why);
    publish();
}

void MachineSignals::input(hanim::machine::sc::InputId input, Signal<bool> signal) {
    inputs_.emplace_back(input, [signal](double value) { signal.set(value >= 0.5); });
    watches_.emplace_back([this, input, signal] {
        const double value = signal() ? 1.0 : 0.0;
        if (machine_->run().value(input) == value) return publish();  // it has it already (a write back)
        const auto written = machine_->set(input, value);
        wrote(written.has_value(), written ? std::string() : written.error().text());
    });
}

void MachineSignals::input(hanim::machine::sc::InputId input, Signal<double> signal) {
    inputs_.emplace_back(input, [signal](double value) { signal.set(value); });
    watches_.emplace_back([this, input, signal] {
        const double value = signal();
        if (machine_->run().value(input) == value) return publish();  // it has it already (a write back)
        const auto written = machine_->set(input, value);
        wrote(written.has_value(), written ? std::string() : written.error().text());
    });
}

void MachineSignals::trigger(hanim::machine::sc::InputId trigger, Signal<std::uint64_t> count) {
    // The count it starts at is no press.
    watches_.emplace_back([this, trigger, count, seen = std::make_shared<std::optional<std::uint64_t>>()] {
        const std::uint64_t now = count();
        const bool rose = *seen && now > **seen;
        *seen = now;
        if (!rose) return;
        const auto fired = machine_->fire(trigger);
        wrote(fired.has_value(), fired ? std::string() : fired.error().text());
    });
}

void MachineSignals::property(std::size_t binding, Signal<double> signal) {
    const auto& bindings = machine_->description().bindings;
    if (binding >= bindings.size()) {
        refused_ = std::format("binding {} of {}", binding, bindings.size());
        return;
    }
    properties_.push_back({.binding = binding, .signal = signal, .published = std::numeric_limits<double>::quiet_NaN()});
    publish();
    const std::size_t index = properties_.size() - 1;
    watches_.emplace_back([this, index, signal] {
        const double value = signal();
        Property& kept = properties_[index];
        if (value == kept.published) return;  // what was published: no one else's write
        if (const auto& binding = machine_->description().bindings[kept.binding]; binding.both_ways) {
            const auto written = machine_->property_changed(kept.binding, value);
            // The input's own signal takes what was written back.
            if (written)
                for (const auto& [input, set] : inputs_)
                    if (input.index == binding.input.index) set(machine_->run().value(input));
            wrote(written.has_value(), written ? std::string() : written.error().text());
        } else {
            wrote(false, std::format("`{}` is bound one way: the machine drives it", machine_->description().bindings[kept.binding].property));
        }
    });
}

void MachineSignals::advance(hanim::seconds by) {
    machine_->advance(by);
    publish();
}

void MachineSignals::publish() {
    if (properties_.empty()) return;
    const auto& bindings = machine_->description().bindings;
    std::array<double, 64> small{};
    std::vector<double> large;
    std::span<double> values = bindings.size() <= small.size() ? std::span<double>(small.data(), bindings.size()) : (large.resize(bindings.size()), std::span<double>(large));
    machine_->bound(values);
    batch([&] {
        for (Property& property : properties_) {
            property.published = values[property.binding];
            property.signal.set(property.published);
        }
    });
}

}  // namespace omui::animation
