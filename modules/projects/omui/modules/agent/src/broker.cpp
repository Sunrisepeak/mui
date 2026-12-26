// Background jobs (omui.agent:broker).
module omui.agent;

import std;
import omui.core;
import omui.view;
import meng.agent.control;

namespace omui::agent {

void Progress::set(double fraction, std::string doing) {
    const std::scoped_lock guard(lock_);
    fraction_ = std::clamp(fraction, 0.0, 1.0);
    if (!doing.empty()) doing_ = std::move(doing);
}

std::pair<double, std::string> Progress::get() const {
    const std::scoped_lock guard(lock_);
    return {fraction_, doing_};
}

namespace {

enum class JobState : std::uint8_t { running, done, failed, cancelled };

std::string_view state_name(JobState state) {
    switch (state) {
    case JobState::running:   return "running";
    case JobState::done:      return "done";
    case JobState::failed:    return "failed";
    case JobState::cancelled: return "cancelled";
    }
    return "running";
}

struct Job {
    std::string       id, name, actor;
    JobState         state = JobState::running;  // the UI thread's
    Progress          progress;
    std::stop_source  stop;
    Value             result;
    std::string       error;
    std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now(), ended{};
};

}  // namespace

struct JobBroker::Impl {
    // The runtime while the broker lives: the work posts its end to its queue under this lock,
    // and the broker going takes it away first, so a late end posts nowhere.
    std::mutex                                                  posting;
    Runtime*                                                    runtime;
    std::map<std::string, std::shared_ptr<Job>, std::less<>>   jobs;  // the UI thread's
    std::vector<std::string>                                    order;  // ids, oldest first
    std::uint64_t                                               next = 1;
    std::vector<std::string>                                    added;

    explicit Impl(Runtime& rt) : runtime(&rt) {}

    Value value_of(const Job& job) const {
        const auto [fraction, doing] = job.progress.get();
        const auto until = job.state == JobState::running ? std::chrono::steady_clock::now() : job.ended;
        Value out = Value{}
                        .set("job", job.id)
                        .set("name", job.name)
                        .set("actor", job.actor)
                        .set("state", std::string(state_name(job.state)))
                        .set("progress", job.state == JobState::done ? 1.0 : fraction)
                        .set("seconds", std::round(std::chrono::duration<double>(until - job.started).count() * 1000) / 1000);
        if (!doing.empty()) out.set("doing", doing);
        if (job.state == JobState::done) out.set("result", job.result);
        if (!job.error.empty()) out.set("error", job.error);
        return out;
    }

    // The end of a job's work, on the UI thread: its commit run — unless it was cancelled meanwhile.
    void ended(const std::shared_ptr<Job>& job, JobWork outcome) {
        if (job->state != JobState::running) return;  // cancelled: what it made is not committed
        if (!outcome) {
            job->state = JobState::failed;
            job->error = outcome.error().message;
        } else if (auto committed = (*outcome)()) {
            job->state = JobState::done;
            job->result = std::move(*committed);
        } else {
            job->state = JobState::failed;
            job->error = committed.error().message;
        }
        job->ended = std::chrono::steady_clock::now();
    }
};

JobBroker::JobBroker(Runtime& runtime) : impl_(std::make_shared<Impl>(runtime)) {
    const auto add = [&](std::string_view name, VerbFn fn) {
        const auto entry = std::ranges::find(jobs::catalog, name, [](const auto& op) { return op.operation.name; });
        if (entry == jobs::catalog.end()) return;
        if (runtime.verbs().add(verb_of(*entry), std::move(fn))) impl_->added.emplace_back(name);
    };
    add("job.list", [this](const Value& args) -> VerbResult { return list(args.get("all") && args.get("all")->as_bool()); });
    add("job.status", [this](const Value& args) -> VerbResult {
        const Value* id = args.get("job");
        Value out = status(id ? id->as_string() : std::string_view{});
        if (out.is_null()) return std::unexpected(std::format("no job `{}` (job.list lists them)", id ? id->as_string() : std::string_view{}));
        return out;
    });
    add("job.cancel", [this](const Value& args) -> VerbResult {
        const Value* id = args.get("job");
        const std::string_view name = id ? id->as_string() : std::string_view{};
        if (!cancel(name)) return std::unexpected(std::format("no running job `{}` (job.list lists them)", name));
        return status(name);
    });
}

JobBroker::~JobBroker() {
    for (const auto& [id, job] : impl_->jobs)
        if (job->state == JobState::running) job->stop.request_stop();
    {
        const std::scoped_lock guard(impl_->posting);
        for (const std::string& name : impl_->added) (void)impl_->runtime->verbs().remove(name);
        impl_->runtime = nullptr;  // a work ending from now on posts nowhere
    }
}

std::string JobBroker::submit(JobSpec spec) {
    Impl& d = *impl_;
    auto job = std::make_shared<Job>();
    job->id = std::format("j{}", d.next++);
    job->name = std::move(spec.name);
    const auto call = d.runtime->current_invocation();
    job->actor = call ? call->actor.text() : std::string("person:host");
    d.jobs.emplace(job->id, job);
    d.order.push_back(job->id);
    const std::weak_ptr<Impl> broker = impl_;
    (void)Tasks::shared().spawn(
        [broker, job, work = std::move(spec.work)](std::stop_token) mutable {
            JobWork outcome = job->stop.stop_requested() ? JobWork(std::unexpected(Failure("cancelled before it began")))
                                                            : work(job->stop.get_token(), job->progress);
            const auto impl = broker.lock();
            if (!impl) return;
            const std::scoped_lock guard(impl->posting);
            if (!impl->runtime) return;
            impl->runtime->queue().post([broker, job, outcome = std::move(outcome)]() mutable {
                if (const auto alive = broker.lock()) alive->ended(job, std::move(outcome));
            });
        });
    return job->id;
}

bool JobBroker::cancel(std::string_view id) {
    const auto found = impl_->jobs.find(id);
    if (found == impl_->jobs.end() || found->second->state != JobState::running) return false;
    Job& job = *found->second;
    job.state = JobState::cancelled;
    job.ended = std::chrono::steady_clock::now();
    job.stop.request_stop();
    return true;
}

Value JobBroker::status(std::string_view id) const {
    const auto found = impl_->jobs.find(id);
    return found == impl_->jobs.end() ? Value{} : impl_->value_of(*found->second);
}

Value JobBroker::list(bool all) const {
    Value::List out;
    std::size_t ended_shown = 0;
    for (const std::string& id : impl_->order | std::views::reverse) {
        const Job& job = *impl_->jobs.at(id);
        if (job.state != JobState::running && !all && ++ended_shown > 10) continue;
        out.push_back(impl_->value_of(job));
    }
    return Value{}.set("jobs", Value(std::move(out))).set("running", static_cast<std::int64_t>(running()));
}

std::size_t JobBroker::running() const {
    return static_cast<std::size_t>(std::ranges::count_if(impl_->jobs, [](const auto& entry) { return entry.second->state == JobState::running; }));
}

}  // namespace omui::agent
