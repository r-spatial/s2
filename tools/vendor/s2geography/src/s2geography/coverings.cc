
#include "s2geography/coverings.h"

#include <s2/s2cell_id.h>
#include <s2/s2earth.h>
#include <s2/s2latlng_rect_bounder.h>
#include <s2/s2lax_loop_shape.h>
#include <s2/s2region_coverer.h>
#include <s2/s2shape_index_buffered_region.h>
#include <s2/s2shapeutil_contains_brute_force.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <limits>

#include "s2geography/accessors-geog.h"
#include "s2geography/accessors.h"
#include "s2geography/geoarrow-geography.h"
#include "s2geography/geography.h"
#include "s2geography/sedona_udf/sedona_udf_internal.h"

namespace s2geography {

S2Point s2_point_on_surface(const Geography& geog, S2RegionCoverer& coverer) {
  if (s2_is_empty(geog)) {
    return S2Point();
  }

  int dimension = s2_dimension(geog);
  if (dimension == 2) {
    std::unique_ptr<S2Region> region = geog.Region();
    S2CellUnion covering = coverer.GetInteriorCovering(*region);

    // Take center of cell with smallest level (biggest)
    int min_level = 31;
    S2Point pt;
    for (const S2CellId& id : covering) {
      if (id.level() < min_level) {
        // Already normalized
        pt = id.ToPoint();
        min_level = id.level();
      }
    }

    return pt;
  }

  if (dimension == 0) {
    // For point, return point closest to centroid
    S2Point centroid = s2_centroid(geog);

    S1Angle nearest_dist = S1Angle::Infinity();
    S1Angle dist;
    S2Point closest_pt;
    for (int i = 0; i < geog.num_shapes(); i++) {
      auto shape = geog.Shape(i);
      for (int j = 0; j < shape->num_edges(); j++) {
        S2Shape::Edge e = shape->edge(j);
        dist = S1Angle(e.v0, centroid);
        if (dist < nearest_dist) {
          nearest_dist = dist;
          closest_pt = e.v0;
        }
      }
    }

    return closest_pt;
  }

  throw Exception("s2_point_on_surface() not implemented for polyline");
}

void s2_covering(const Geography& geog, std::vector<S2CellId>* covering,
                 S2RegionCoverer& coverer) {
  coverer.GetCovering(*geog.Region(), covering);
}

void s2_interior_covering(const Geography& geog,
                          std::vector<S2CellId>* covering,
                          S2RegionCoverer& coverer) {
  coverer.GetInteriorCovering(*geog.Region(), covering);
}

void s2_covering_buffered(const ShapeIndexGeography& geog,
                          double distance_radians,
                          std::vector<S2CellId>* covering,
                          S2RegionCoverer& coverer) {
  S2ShapeIndexBufferedRegion region(&geog.ShapeIndex(),
                                    S1ChordAngle::Radians(distance_radians));
  coverer.GetCovering(region, covering);
}

void LatLngRectBounder::Clear() { bounds_ = S2LatLngRect::Empty(); }

S2LatLngRect LatLngRectBounder::Finish() const { return bounds_; }

// Choose a radian endpoint whose conversion back to degrees contains the
// supplied lower bound. Negating the input and result gives an upper bound.
static double LowerBoundRadians(double degrees) {
  S1Angle angle = S1Angle::Degrees(degrees);
  if (angle.degrees() > degrees) {
    return std::nextafter(angle.radians(),
                          -std::numeric_limits<double>::infinity());
  }
  return angle.radians();
}

void LatLngRectBounder::UpdateRect(double x_lo, double y_lo, double x_hi,
                                   double y_hi) {
  x_lo = std::remainder(x_lo, 360.0);
  x_hi = std::remainder(x_hi, 360.0);
  R1Interval lat(LowerBoundRadians(std::clamp(y_lo, -90.0, 90.0)),
                 -LowerBoundRadians(-std::clamp(y_hi, -90.0, 90.0)));
  double lng_lo = LowerBoundRadians(x_lo);
  double lng_hi = -LowerBoundRadians(-x_hi);
  // Outward rounding can close the gap in a nearly full wrapped interval.
  S1Interval lng = x_lo > x_hi && lng_lo <= lng_hi ? S1Interval::Full()
                                                   : S1Interval(lng_lo, lng_hi);
  bounds_ = bounds_.Union(S2LatLngRect(lat, lng).PolarClosure());
}

void LatLngRectBounder::Update(const GeoArrowGeography& value) {
  if (value.is_empty()) {
    return;
  }

  auto rect =
      BoundPoints(value).Union(BoundLines(value)).Union(BoundLoops(value));
  // S2LatLngRectBounder::GetBound() pads latitude for spherical edges.
  // The degree/radian round trip needs a margin on both axes.
  // Two epsilons are one radian ULP at pi, the largest endpoint magnitude.
  const auto margin = S2LatLng::FromRadians(2 * DBL_EPSILON, 2 * DBL_EPSILON);
  bounds_ = bounds_.Union(rect.Expanded(margin).PolarClosure());
}

S2LatLngRect LatLngRectBounder::BoundPoints(const GeoArrowGeography& value) {
  if (value.points()->is_empty()) {
    return S2LatLngRect::Empty();
  }

  S1Interval xs;
  R1Interval ys;
  value.points()->geom().VisitNativeVertices(
      [&](const internal::GeoArrowVertex& v) {
        S2LatLng ll = S2LatLng::FromDegrees(v.lat, v.lng).Normalized();
        xs.AddPoint(ll.lng().radians());
        ys.AddPoint(ll.lat().radians());
        return true;
      });

  return S2LatLngRect(ys, xs);
}

void LatLngRectBounder::ExpandByDistance(double distance_meters) {
  S1Angle distance =
      S1Angle::Radians(distance_meters / S2Earth::RadiusMeters());
  bounds_ = bounds_.ExpandedByDistance(distance);
}

void LatLngRectBounder::ExpandByDistanceWithRadius(double distance_meters,
                                                   double radius) {
  S1Angle distance = S1Angle::Radians(distance_meters / radius);
  bounds_ = bounds_.ExpandedByDistance(distance);
}

S2LatLngRect LatLngRectBounder::BoundLines(const GeoArrowGeography& value) {
  S2LatLngRect bounds = S2LatLngRect::Empty();

  value.lines()->geom().VisitChains([&](const GeoArrowChain& c) {
    S2LatLngRectBounder bounder;
    c.VisitNativeVertices([&](const internal::GeoArrowVertex& v) {
      S2LatLng ll = S2LatLng::FromDegrees(v.lat, v.lng).Normalized();
      bounder.AddLatLng(ll);
      return true;
    });
    bounds = bounds.Union(bounder.GetBound());
    return true;
  });

  return bounds;
}

S2LatLngRect LatLngRectBounder::BoundLoops(const GeoArrowGeography& value) {
  S2LatLngRect bounds = S2LatLngRect::Empty();
  S2LaxLoopShape shell;

  // Adapted from the s2loop.cc implementation of bounding
  value.polygons()->geom().VisitLoops(&scratch_, [&](const GeoArrowLoop& loop) {
    // Only non-empty shells contribute to the bounds of valid polygons
    if (loop.is_hole() || loop.size() == 0) {
      return true;
    }

    // Containment must use a reference point for this shell, not for the
    // combined polygon shape: other shells/holes can change whether the
    // combined shape contains the reference point.
    scratch_.clear();
    loop.VisitVertices(0, loop.size() - 1, [&](const S2Point& vertex) {
      scratch_.push_back(vertex);
      return true;
    });
    shell.Init(scratch_);

    S2LatLngRectBounder bounder;
    loop.VisitNativeVertices([&](const internal::GeoArrowVertex& v) {
      bounder.AddLatLng(S2LatLng::FromDegrees(v.lat, v.lng).Normalized());
      return true;
    });
    S2LatLngRect b = bounder.GetBound();

    // Check north pole containment
    if (s2shapeutil::ContainsBruteForce(shell, S2Point(0, 0, 1))) {
      b = S2LatLngRect(R1Interval(b.lat().lo(), M_PI_2), S1Interval::Full());
    }

    // If a loop contains the south pole, then either it wraps entirely
    // around the sphere (full longitude range), or it also contains the
    // north pole in which case b.lng().is_full() due to the test above.
    // Either way, we only need to do the south pole containment test if
    // b.lng().is_full().
    if (b.lng().is_full()) {
      if (s2shapeutil::ContainsBruteForce(shell, S2Point(0, 0, -1))) {
        b.mutable_lat()->set_lo(-M_PI_2);
      }
    }

    bounds = bounds.Union(b);
    return true;
  });

  return bounds;
}

namespace sedona_udf {

static constexpr int kDefaultMinLevel = 0;
static constexpr int kDefaultMaxLevel = S2CellId::kMaxLevel;
static constexpr int kDefaultMaxCells = 8;
static constexpr int kMaxMaxCells = std::numeric_limits<int>::max();

void ValidateCoveringOptions(int64_t min_level, int64_t max_level,
                             int64_t max_cells) {
  if (min_level < 0 || min_level > S2CellId::kMaxLevel) {
    throw Exception("min_level must be between 0 and 30");
  }

  if (max_level < 0 || max_level > S2CellId::kMaxLevel) {
    throw Exception("max_level must be between 0 and 30");
  }

  if (min_level > max_level) {
    throw Exception("min_level must be less than or equal to max_level");
  }

  if (max_cells < 1) {
    throw Exception("max_cells must be greater than 0");
  }

  if (max_cells > kMaxMaxCells) {
    throw Exception("max_cells must be less than or equal to 2147483647");
  }
}

void AppendCoveringCellIds(const GeoArrowGeography& value, int64_t min_level,
                           int64_t max_level, int64_t max_cells,
                           ListOutputBuilder<IntOutputBuilder>* out,
                           std::vector<S2CellId>* covering,
                           S2RegionCoverer* coverer) {
  ValidateCoveringOptions(min_level, max_level, max_cells);

  if (value.is_empty()) {
    out->Append();
    return;
  }

  // Canonically consider the S2CellId of a Point to be its covering. If a
  // maximum level is specified, return the containing parent at that level.
  auto pt = value.Point();
  if (pt) {
    S2CellId id(*pt);
    if (max_level < S2CellId::kMaxLevel) {
      id = id.parent(static_cast<int>(max_level));
    }

    out->items().Append(static_cast<int64_t>(id.id()));
    out->Append();
    return;
  }

  S2RegionCoverer::Options* options = coverer->mutable_options();
  options->set_min_level(static_cast<int>(min_level));
  options->set_max_level(static_cast<int>(max_level));
  options->set_max_cells(static_cast<int>(max_cells));

  // For now, don't make any attempt to optimize calculating this.
  // This will build a shape index for each item and may be slow.
  // We may want to consider just implementing S2Region for the
  // GeoArrowGeography.
  covering->clear();
  coverer->GetCovering(*value.Region(), covering);
  for (const S2CellId id : *covering) {
    out->items().Append(static_cast<int64_t>(id.id()));
  }

  out->Append();
}

struct CellIdFromPointExec {
  using arg0_t = GeoArrowGeographyInputView;
  using out_t = IntOutputBuilder;

  void Exec(arg0_t::c_type value, out_t* out) {
    if (value.is_empty()) {
      out->AppendNull();
      return;
    }

    auto pt = value.Point();
    if (!pt) {
      throw Exception("Can't compute point cell ID from a non-point geography");
    }

    S2CellId id(*pt);
    out->Append(static_cast<int64_t>(id.id()));
  }
};

struct CoveringCellIdsExec {
  using arg0_t = GeoArrowGeographyInputView;
  using out_t = ListOutputBuilder<IntOutputBuilder>;

  void Exec(arg0_t::c_type value, out_t* out) {
    AppendCoveringCellIds(value, kDefaultMinLevel, kDefaultMaxLevel,
                          kDefaultMaxCells, out, &covering_, &coverer_);
  }

  std::vector<S2CellId> covering_;
  S2RegionCoverer coverer_;
};

struct CoveringCellIdsMinLevelExec {
  using arg0_t = GeoArrowGeographyInputView;
  using arg1_t = IntInputView;
  using out_t = ListOutputBuilder<IntOutputBuilder>;

  void Exec(arg0_t::c_type value, arg1_t::c_type min_level, out_t* out) {
    AppendCoveringCellIds(value, min_level, kDefaultMaxLevel, kDefaultMaxCells,
                          out, &covering_, &coverer_);
  }

  std::vector<S2CellId> covering_;
  S2RegionCoverer coverer_;
};

struct CoveringCellIdsLevelRangeExec {
  using arg0_t = GeoArrowGeographyInputView;
  using arg1_t = IntInputView;
  using arg2_t = IntInputView;
  using out_t = ListOutputBuilder<IntOutputBuilder>;

  void Exec(arg0_t::c_type value, arg1_t::c_type min_level,
            arg2_t::c_type max_level, out_t* out) {
    AppendCoveringCellIds(value, min_level, max_level, kDefaultMaxCells, out,
                          &covering_, &coverer_);
  }

  std::vector<S2CellId> covering_;
  S2RegionCoverer coverer_;
};

struct CoveringCellIdsLevelRangeMaxCellsExec {
  using arg0_t = GeoArrowGeographyInputView;
  using arg1_t = IntInputView;
  using arg2_t = IntInputView;
  using arg3_t = IntInputView;
  using out_t = ListOutputBuilder<IntOutputBuilder>;

  void Exec(arg0_t::c_type value, arg1_t::c_type min_level,
            arg2_t::c_type max_level, arg3_t::c_type max_cells, out_t* out) {
    AppendCoveringCellIds(value, min_level, max_level, max_cells, out,
                          &covering_, &coverer_);
  }

  std::vector<S2CellId> covering_;
  S2RegionCoverer coverer_;
};

struct BoundingBoxExec {
  using arg0_t = GeoArrowGeographyInputView;
  using out_t = StructOutputBuilder<DoubleOutputBuilder, DoubleOutputBuilder,
                                    DoubleOutputBuilder, DoubleOutputBuilder>;

  void Init(arg0_t* input, out_t* out) {
    S2GEOGRAPHY_UNUSED(input);
    out->SetNames({"xmin", "ymin", "xmax", "ymax"});
  }

  void Exec(arg0_t::c_type value, out_t* out) {
    if (value.is_empty()) {
      out->AppendNull();
      return;
    }

    bounder_.Clear();
    bounder_.Update(value);
    S2LatLngRect bounds = bounder_.Finish();
    out->field<0>().Append(bounds.lng_lo().degrees());
    out->field<1>().Append(bounds.lat_lo().degrees());
    out->field<2>().Append(bounds.lng_hi().degrees());
    out->field<3>().Append(bounds.lat_hi().degrees());
    out->Append();
  }

  LatLngRectBounder bounder_;
};

void CellIdFromPointKernel(struct SedonaCScalarKernel* out) {
  InitUnaryKernel<CellIdFromPointExec>(out, "s2_cellidfrompoint");
}

void CoveringCellIdsKernel(struct SedonaCScalarKernel* out) {
  InitUnaryKernel<CoveringCellIdsExec>(out, "s2_coveringcellids");
}

void CoveringCellIdsMinLevelKernel(struct SedonaCScalarKernel* out) {
  InitBinaryKernel<CoveringCellIdsMinLevelExec>(out, "s2_coveringcellids");
}

void CoveringCellIdsLevelRangeKernel(struct SedonaCScalarKernel* out) {
  InitTernaryKernel<CoveringCellIdsLevelRangeExec>(out, "s2_coveringcellids");
}

void CoveringCellIdsLevelRangeMaxCellsKernel(struct SedonaCScalarKernel* out) {
  InitQuaternaryKernel<CoveringCellIdsLevelRangeMaxCellsExec>(
      out, "s2_coveringcellids");
}

void BoundingBoxKernel(struct SedonaCScalarKernel* out) {
  InitUnaryKernel<BoundingBoxExec>(out, "st_boundingbox");
}

}  // namespace sedona_udf

}  // namespace s2geography
