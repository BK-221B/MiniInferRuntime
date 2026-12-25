#include <atomic>
#include <condition_variable>
#include <mutex>
#include <queue>
/*
四态行为矩阵：
| 操作 \ 队列状态    | 满（未关闭）                            | 空（未关闭） |
已关闭但未排空 | 已关闭且已排空 | | :---               | :--- | :--- | :--- |
:---           | | 阻塞放入 (push)    | 阻塞等待；有空位放入->true，close->false
| 放入->true                              | false          | false          | |
阻塞取出 (pop)     | 取出->true                              |
阻塞等待；有元素取出->true，close->false | 取出->true     | false          | |
幂等关闭 (close)   | 置关闭并唤醒全部等待者                   |
置关闭并唤醒全部等待者                   | 幂等           | 幂等           |
*/

template <typename T> class BoundedQueue {
public:
  explicit BoundedQueue(size_t capacity) : capicity_(capacity), closed_(false) {
    if (capicity_ == 0)
      throw std::invalid_argument("capacity must be greater than zero");
  }
  ~BoundedQueue() = default;
  bool push(T value) {
    std::unique_lock<std::mutex> lock(mutex_);
    cv_not_full_.wait(
        lock, [this]() { return closed_ || queue_.size() < capicity_; });
    if (closed_) {
      return false;
    }
    queue_.push(std::move(value));
    cv_not_empty_.notify_one();
    return true;
  }
  bool pop(T &value) {
    std::unique_lock<std::mutex> lock(mutex_);
    cv_not_empty_.wait(lock, [this]() { return closed_ || !queue_.empty(); });
    if (queue_.empty() && closed_) {
      return false;
    }
    value = std::move(queue_.front());
    queue_.pop();
    cv_not_full_.notify_one();
    return true;
  }
  bool close() {
    bool change_ = false;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (!closed_) {
        closed_ = true;
        change_ = true;
      }
    }
    if (!closed_) {
      cv_not_full_.notify_all();
      cv_not_empty_.notify_all();
    }
    return change_;
  }
  bool is_closed() {
    std::lock_guard<std::mutex> lock(mutex_);
    return closed_;
  }

private:
  size_t capicity_;
  std::queue<T> queue_;
  std::mutex mutex_;
  std::condition_variable cv_not_full_;
  std::condition_variable cv_not_empty_;
  bool closed_;
};