// Stand-in for Microsoft's <ppltasks.h>, which MinGW lacks and VSTGUI's Windows task
// executor includes. Only what that file uses: concurrency::task<void> and then().
#pragma once

#include <future>
#include <memory>
#include <thread>
#include <utility>

namespace concurrency
{

template <typename T>
class task;

// shortcut: one detached thread per task, use a thread pool if VSTGUI ever schedules many
template <>
class task<void>
{
public:
	task() = default;

	template <typename F>
	explicit task(F inFunction)
	{
		// a promise's future, unlike std::async's, may be released by the task itself
		auto const promise = std::make_shared<std::promise<void>>();
		mDone = promise->get_future().share();
		std::thread([function = std::move(inFunction), promise]() mutable
		{
			function();
			promise->set_value();
		}).detach();
	}

	// run inFunction after this task is done
	template <typename F>
	task then(F inFunction) const
	{
		return task([previous = mDone, function = std::move(inFunction)]() mutable
		{
			previous.wait();
			function();
		});
	}

private:
	std::shared_future<void> mDone;
};

}  // namespace concurrency
