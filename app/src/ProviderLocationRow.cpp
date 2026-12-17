// SPDX-License-Identifier: MPL-2.0
#include "ProviderLocationRow.hpp"

#include <algorithm>
#include <cstdio>

namespace urnw {

std::string PlaceLabel(const ProviderLocationRow& row) {
  std::string label;
  for (const std::string* part : {&row.city, &row.region, &row.country}) {
    if (part->empty()) continue;
    if (!label.empty()) label += ", ";
    label += *part;
  }
  return label;
}

std::string CoordinatesLabel(const ProviderLocationRow& row) {
  if (!row.hasCoordinates) return "\xE2\x80\x94";  // em dash
  char buf[64];
  // always the C locale's '.' decimal point, matching the other apps
  std::snprintf(buf, sizeof(buf), "%.4f, %.4f", row.lat, row.lon);
  return buf;
}

std::string IpFamilyTag(const ProviderLocationRow& row) {
  // the SDK's three labels (sdk ip_family.go); anything else is the v4 rule
  if (row.ipFamilyLabel == "both" || row.ipFamilyLabel == "v6") return row.ipFamilyLabel;
  return "v4";
}

std::vector<ProviderExtender> PairProviderExtenders(const std::string& ips,
                                                    const std::string& colorHexes) {
  const std::vector<std::string> ipList = extender::SplitList(ips);
  const std::vector<std::string> colorList = extender::SplitList(colorHexes);
  // by index, as far as both lists go: an unpaired tail has no color of its own
  const size_t paired = std::min(ipList.size(), colorList.size());
  std::vector<ProviderExtender> extenders;
  extenders.reserve(paired);
  for (size_t i = 0; i < paired; ++i) {
    extenders.push_back(ProviderExtender{ipList[i], colorList[i]});
  }
  return extenders;
}

std::vector<std::string> ExtenderColorHexes(const ProviderLocationRow& row) {
  std::vector<std::string> colorHexes;
  colorHexes.reserve(row.extenders.size());
  for (const ProviderExtender& onRoute : row.extenders) colorHexes.push_back(onRoute.colorHex);
  return colorHexes;
}

extender::Rings RowDotRings(const ProviderLocationRow& row) {
  return extender::RingsFor(kRowDotDiameter, ExtenderColorHexes(row),
                            extender::Collapse::LastDrawn);
}

int OldestPlottableIndex(const std::vector<ProviderLocationRow>& rows) {
  // Searched by STAMP, not by position: the rows arrive in the view
  // controller's display order (west to east), which says nothing about how
  // long anything has been connected. A zero stamp is "unknown" -- the sdk
  // sorts those last, so one only wins when nothing else is plottable.
  int best = -1;
  int64_t bestSince = 0;
  for (size_t i = 0; i < rows.size(); ++i) {
    if (!rows[i].plottable()) continue;
    const int64_t since = rows[i].connectedSinceMillis;
    const bool better = best < 0 ||                        // nothing yet
                        (bestSince == 0 && since != 0) ||  // any stamp beats none
                        (bestSince != 0 && since != 0 && since < bestSince);
    if (better) {
      best = static_cast<int>(i);
      bestSince = since;
    }
  }
  return best;
}

}  // namespace urnw
