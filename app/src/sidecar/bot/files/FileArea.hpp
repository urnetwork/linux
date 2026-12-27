// The files of the runs: which one it is, its text and what else changed it (T43 to T46).
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include "sidecar/Areas.hpp"

namespace urnw::sidecar::bot {

void AddFiles(Areas& areas);
#ifdef UR_DEVELOPER_SHELL
void AddFilePreviews(Areas& areas);  // FilePreviews.cpp
void AddDocumentPreviews(Areas& areas);  // DocumentPreviews.cpp
#endif

}  // namespace urnw::sidecar::bot
