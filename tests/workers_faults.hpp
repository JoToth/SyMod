#pragma once
namespace symod_test {
enum class WorkersFault { none, socket_pair, send_data, read_artifact };
extern thread_local WorkersFault workers_fault;
}
