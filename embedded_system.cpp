#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <iostream>
#include <thread>

// ============================================================================
// 1. HARDWARE ABSTRACTION LAYER (HAL) INTERFACES
// ============================================================================

enum class PinState : uint8_t { LOW = 0, HIGH = 1 };

class IGPIO {
public:
  virtual ~IGPIO() = default;
  virtual void write(PinState state) noexcept = 0;
  virtual PinState read() const noexcept = 0;
  virtual void toggle() noexcept = 0;
};

class IADC {
public:
  virtual ~IADC() = default;
  virtual uint16_t read_raw() noexcept = 0;
  virtual float read_voltage(float vref = 3.3f) noexcept = 0;
};

// ============================================================================
// 2. SIMULATED HARDWARE DRIVERS (Swappable with STM32/ESP32 Register Drivers)
// ============================================================================

class SimulatedLED : public IGPIO {
private:
  PinState state_{PinState::LOW};
  const char *name_;

public:
  explicit SimulatedLED(const char *name) : name_(name) {}

  void write(PinState state) noexcept override {
    state_ = state;
    std::cout << "[GPIO HAL] " << name_ << " set to: "
              << (state_ == PinState::HIGH ? "HIGH (ON)" : "LOW (OFF)") << "\n";
  }

  PinState read() const noexcept override { return state_; }

  void toggle() noexcept override {
    write(state_ == PinState::LOW ? PinState::HIGH : PinState::LOW);
  }
};

class SimulatedTempSensor : public IADC {
private:
  uint16_t raw_val_{2048}; // 12-bit ADC midpoint

public:
  uint16_t read_raw() noexcept override {
    // Simulate minor temperature jitter
    raw_val_ = static_cast<uint16_t>(2000 + (rand() % 200));
    return raw_val_;
  }

  float read_voltage(float vref = 3.3f) noexcept override {
    return (read_raw() / 4095.0f) * vref;
  }

  float read_celsius() noexcept {
    // LM35 style scaling: 10mV / degree C
    return read_voltage() * 100.0f;
  }
};

// ============================================================================
// 3. LOCK-FREE FIXED-SIZE EVENT QUEUE (No Dynamic Memory Allocation)
// ============================================================================

enum class EventType : uint8_t {
  NONE = 0,
  TEMP_READING_READY,
  OVERHEAT_WARNING,
  SYSTEM_HEARTBEAT
};

struct Event {
  EventType type{EventType::NONE};
  uint32_t payload{0};
};

template<typename T, std::size_t Capacity> class EmbeddedQueue {
private:
  std::array<T, Capacity> buffer_{};
  std::size_t head_{0};
  std::size_t tail_{0};
  std::size_t size_{0};

public:
  bool push(const T &item) noexcept {
    if (size_ >= Capacity)
      return false; // Queue Full
    buffer_[tail_] = item;
    tail_ = (tail_ + 1) % Capacity;
    ++size_;
    return true;
  }

  bool pop(T & out_item) noexcept {
    if (size_ == 0)
      return false; // Queue Empty
    out_item = buffer_[head_];
    head_ = (head_ + 1) % Capacity;
    --size_;
    return true;
  }

  [[nodiscard]] std::size_t size() const noexcept { return size_; }
  [[nodiscard]] bool empty() const noexcept { return size_ == 0; }
};

// ============================================================================
// 4. NON-PREEMPTIVE TASK SCHEDULER
// ============================================================================

struct Task {
  const char *name;
  std::function<void()> callback;
  uint32_t interval_ms;
  uint64_t last_run_ms{0};
};

template<std::size_t MaxTasks> class TaskScheduler {
private:
  std::array<Task, MaxTasks> tasks_{};
  std::size_t task_count_{0};

  static uint64_t get_millis() noexcept {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch())
        .count();
  }

public:
  bool add_task(const char *name, std::function<void()> cb,
                uint32_t interval_ms) noexcept {
    if (task_count_ >= MaxTasks)
      return false;
    tasks_[task_count_] = Task{name, cb, interval_ms, get_millis()};
    task_count_++;
    return true;
  }

  void run_tick() noexcept {
    uint64_t current_time = get_millis();
    for (std::size_t i = 0; i < task_count_; ++i) {
      if (current_time - tasks_[i].last_run_ms >= tasks_[i].interval_ms) {
        tasks_[i].callback();
        tasks_[i].last_run_ms = current_time;
      }
    }
  }
};

// ============================================================================
// 5. APPLICATION LOGIC & MAIN LOOP
// ============================================================================

int main() {
  std::cout << "===========================================\n";
  std::cout << "  Embedded C++ Event-Driven System Framework \n";
  std::cout << "===========================================\n\n";

  SimulatedLED status_led("Status LED (Pin A5)");
  SimulatedLED alarm_led("Alarm LED (Pin B1)");
  SimulatedTempSensor temp_sensor;

  EmbeddedQueue<Event, 16> event_queue;
  TaskScheduler<3> scheduler;

  // Task 1: Heartbeat LED Toggle (Runs every 500ms)
  scheduler.add_task(
      "Heartbeat",
      [&status_led, &event_queue]() {
        status_led.toggle();
        event_queue.push(Event{EventType::SYSTEM_HEARTBEAT, 0});
      },
      500);

  // Task 2: Analog Sensor Sampling (Runs every 1000ms)
  scheduler.add_task(
      "SensorSampler",
      [&temp_sensor, &event_queue]() {
        float temp = temp_sensor.read_celsius();
        uint32_t packed_temp = static_cast<uint32_t>(temp * 100.0f);
        event_queue.push(Event{EventType::TEMP_READING_READY, packed_temp});

        if (temp > 16.5f) { // Simulated threshhold
          event_queue.push(Event{EventType::OVERHEAT_WARNING, packed_temp});
        }
      },
      1000);

  // Task 3: Event Handler Loop (Processes queue every 100ms)
  scheduler.add_task(
      "EventHandler",
      [&event_queue, &alarm_led]() {
        Event ev;
        while (event_queue.pop(ev)) {
          switch (ev.type) {
          case EventType::SYSTEM_HEARTBEAT:
            std::cout << "[Event Bus] Heartbeat Event Received.\n";
            break;
          case EventType::TEMP_READING_READY: {
            float deg_c = ev.payload / 100.0f;
            std::cout << "[Event Bus] Temp Sensor Value: " << deg_c << " C\n";
            break;
          }
          case EventType::OVERHEAT_WARNING: {
            float deg_c = ev.payload / 100.0f;
            std::cout << "\033[1;31m[ALARM] OVERHEAT DETECTED: " << deg_c
                      << " C!\033[0m\n";
            alarm_led.write(PinState::HIGH);
            break;
          }
          default:
            break;
          }
        }
      },
      100);

  // Execution loop running for 5 seconds
  auto start_time = std::chrono::steady_clock::now();
  while (true) {
    scheduler.run_tick();
    std::this_thread::sleep_for(std::chrono::milliseconds(10));

    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
                       std::chrono::steady_clock::now() - start_time)
                       .count();
    if (elapsed >= 5)
      break;
  }

  std::cout << "\n[System] Shutting down execution framework safely.\n";
  return 0;
}