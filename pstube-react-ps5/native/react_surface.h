#pragma once
#include "../src/shared/app_ui.h"
namespace pstube_react {
using Log=void(*)(const char*,...);
bool initialize(Log log);
void shutdown();
bool browse(smarttube::Canvas& canvas,const smarttube::BrowseView& view,
            int settingsGroup,int setting,const std::vector<std::string>& options,
            const smarttube::Keyboard* keyboard=nullptr);
}
