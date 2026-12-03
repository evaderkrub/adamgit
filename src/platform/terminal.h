#pragma once
#include "app/repository.h"
#include <memory>
namespace tpl::platform {
class Terminal {
    struct Impl;
    std::unique_ptr<Impl> impl;

  public:
    Terminal();
    ~Terminal();
    bool start(const app::Tab &tab, std::string &error);
    bool pump(app::Tab &tab);
};
} // namespace tpl::platform
