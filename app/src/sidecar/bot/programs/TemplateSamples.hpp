// Values for the previews of templates, their checks and an evaluation (T50 to T53).
// Nothing in them is anyone's: the names and paths are made up. Compiled into a
// developer's build alone.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#ifdef UR_DEVELOPER_SHELL

#include "urnetwork_sdk.hpp"

namespace urnw::sidecar::bot {

urnet::SidecarTemplatesSnapshot TemplatesOf();
// One chosen; all it will do; why another can't be installed; one of its files open; and
// what was made.
urnet::SidecarTemplatesSnapshot TemplateFormOf();
urnet::SidecarTemplatesSnapshot TemplateRepositoryOf();
urnet::SidecarTemplatesSnapshot TemplateOwnOf();
urnet::SidecarTemplatesSnapshot TemplatePlanOf();
urnet::SidecarTemplatesSnapshot TemplateBlockedOf();
urnet::SidecarTemplatesSnapshot TemplateFileOf();
urnet::SidecarTemplatesSnapshot TemplateReceiptOf();
// The drafts of a program that one made.
urnet::SidecarTemplatesSnapshot TemplateDraftsOf();
// The eval suite that teaches a library: its choices, all it will do, and too few tasks.
urnet::SidecarTemplatesSnapshot TemplateTeachOf();
urnet::SidecarTemplatesSnapshot TemplateTeachPlanOf();
urnet::SidecarTemplatesSnapshot TemplateTeachFewOf();

urnet::SidecarTemplateResultsSnapshot TemplateChecksOf();
urnet::SidecarTemplateResultsSnapshot TemplateReportOf();
// Of a skill that few runs opened; of one that was written for a library; and of a library
// that needs none.
urnet::SidecarTemplateResultsSnapshot TemplateSkillReportOf();
urnet::SidecarTemplateResultsSnapshot TemplateTaughtOf();
urnet::SidecarTemplateResultsSnapshot TemplateNotNeededOf();

}  // namespace urnw::sidecar::bot

#endif  // UR_DEVELOPER_SHELL
