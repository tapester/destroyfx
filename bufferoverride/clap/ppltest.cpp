// check of win32/ppltasks.h: chained tasks run in order, and a task may release itself
#include "ppltasks.h"

#include <chrono>
#include <cstdio>
#include <vector>

int main()
{
	std::vector<int> order;  // written by one task at a time
	std::promise<void> finished;
	concurrency::task<void> chain([&] { std::this_thread::sleep_for(std::chrono::milliseconds(20)); order.push_back(1); });
	chain = chain.then([&] { order.push_back(2); });
	chain = chain.then([&] { order.push_back(3); finished.set_value(); });

	std::promise<void> released;
	std::promise<void> assigned;
	auto self = std::make_shared<std::shared_ptr<concurrency::task<void>>>();
	*self = std::make_shared<concurrency::task<void>>([&, self] { assigned.get_future().wait(); self->reset(); released.set_value(); });
	assigned.set_value();

	auto const timeout = std::chrono::seconds(5);
	bool const ok = (finished.get_future().wait_for(timeout) == std::future_status::ready)
					&& (released.get_future().wait_for(timeout) == std::future_status::ready)
					&& (order == std::vector<int>{1, 2, 3});
	std::puts(ok ? "ok" : "FAIL");
	return ok ? 0 : 1;
}
