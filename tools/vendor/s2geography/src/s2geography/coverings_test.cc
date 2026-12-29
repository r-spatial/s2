#include "s2geography/coverings.h"

#include <gtest/gtest.h>
#include <s2/s2cell_id.h>
#include <s2/s2earth.h>
#include <s2/s2latlng.h>

#include <cmath>
#include <limits>
#include <optional>
#include <string>

#include "s2geography/geoarrow-geography.h"
#include "s2geography/sedona_udf/sedona_udf_test_internal.h"

using namespace s2geography;

// Test parameter structure for LatLngRectBounder
struct LatLngRectBounderParam {
  std::string name;
  std::string wkt;
  std::optional<double> xmin;
  std::optional<double> ymin;
  std::optional<double> xmax;
  std::optional<double> ymax;

  friend std::ostream& operator<<(std::ostream& os,
                                  const LatLngRectBounderParam& p) {
    os << p.name;
    return os;
  }
};

class LatLngRectBounderTest
    : public ::testing::TestWithParam<LatLngRectBounderParam> {};

TEST_P(LatLngRectBounderTest, Bounds) {
  const auto& p = GetParam();

  auto test_geom = TestGeometry::FromWKT(p.wkt);
  GeoArrowGeography geog;
  geog.Init(test_geom.geom());

  LatLngRectBounder bounder;
  bounder.Clear();
  bounder.Update(geog);
  S2LatLngRect bounds = bounder.Finish();

  if (!p.xmin.has_value()) {
    // Expect empty bounds
    EXPECT_TRUE(bounds.is_empty()) << "Expected empty bounds for " << p.wkt;
  } else {
    EXPECT_FALSE(bounds.is_empty())
        << "Expected non-empty bounds for " << p.wkt;

    // Pruning requires containment in degrees, even for a one-ULP difference.
    EXPECT_LE(bounds.lng_lo().degrees(), *p.xmin);
    EXPECT_LE(bounds.lat_lo().degrees(), *p.ymin);
    EXPECT_GE(bounds.lng_hi().degrees(), *p.xmax);
    EXPECT_GE(bounds.lat_hi().degrees(), *p.ymax);

    // Also check tightness, including the extrema between vertices of an edge.
    EXPECT_NEAR(bounds.lng_lo().degrees(), *p.xmin, 1e-12);
    EXPECT_NEAR(bounds.lat_lo().degrees(), *p.ymin, 1e-12);
    EXPECT_NEAR(bounds.lng_hi().degrees(), *p.xmax, 1e-12);
    EXPECT_NEAR(bounds.lat_hi().degrees(), *p.ymax, 1e-12);
  }
}

INSTANTIATE_TEST_SUITE_P(
    Coverings, LatLngRectBounderTest,
    ::testing::Values(
        // Empty geometries
        LatLngRectBounderParam{"point_empty", "POINT EMPTY", std::nullopt,
                               std::nullopt, std::nullopt, std::nullopt},
        LatLngRectBounderParam{"linestring_empty", "LINESTRING EMPTY",
                               std::nullopt, std::nullopt, std::nullopt,
                               std::nullopt},
        LatLngRectBounderParam{"polygon_empty", "POLYGON EMPTY", std::nullopt,
                               std::nullopt, std::nullopt, std::nullopt},

        // Points
        LatLngRectBounderParam{"point_origin", "POINT (0 0)", 0, 0, 0, 0},
        LatLngRectBounderParam{"point_antimeridian", "POINT (180 3)", 180, 3,
                               -180, 3},
        LatLngRectBounderParam{"point_north_pole", "POINT (0 90)", -180, 90,
                               180, 90},
        LatLngRectBounderParam{"multipoint_spanning",
                               "MULTIPOINT ((-10 -20), (30 40))", -10, -20, 30,
                               40},
        LatLngRectBounderParam{"multipoint_antimeridian",
                               "MULTIPOINT ((170 10), (-170 11))", 170.0, 10.0,
                               -170.0, 11.0},

        // 3 rounds up and 30 rounds down on a degree/radian round trip.
        LatLngRectBounderParam{"multipoint_rounding",
                               "MULTIPOINT ((3 3), (30 30))", 3, 3, 30, 30},
        LatLngRectBounderParam{"linestring_rounding", "LINESTRING (3 3, 30 30)",
                               3, 3, 30, 30},
        LatLngRectBounderParam{"polygon_rounding",
                               "POLYGON ((3 3, 30 3, 30 30, 3 3))", 3, 3, 30,
                               30},

        // LineStrings
        LatLngRectBounderParam{"linestring_horizontal_equator",
                               "LINESTRING (0 0, 10 0)", 0.0, 0.0, 10.0, 0.0},
        LatLngRectBounderParam{"linestring_vertical", "LINESTRING (0 0, 0 10)",
                               0.0, 0.0, 0.0, 10.0},
        LatLngRectBounderParam{"linestring_diagonal", "LINESTRING (0 1, 10 11)",
                               0.0, 1.0, 10.0, 11.0},
        LatLngRectBounderParam{"linestring_north_pole",
                               "LINESTRING (90 80, -90 80)", -180.0, 80.0,
                               180.0, 90.0},
        LatLngRectBounderParam{"linestring_south_pole",
                               "LINESTRING (90 -80, -90 -80)", -180.0, -90.0,
                               180.0, -80.0},
        LatLngRectBounderParam{"linestring_antimeridian",
                               "LINESTRING (170 10, -170 10)", 170.0, 10.0,
                               -170.0, 10.151081711048134},
        LatLngRectBounderParam{
            "multilinestring_antimeridian",
            "MULTILINESTRING ((160 10, 170 10), (-170 10, -160 10))", 160.0,
            10.0, -160.0, 10.037423045910712},

        // Polygons
        LatLngRectBounderParam{"triangle", "POLYGON ((0 0, 10 0, 5 10, 0 0))",
                               0.0, 0.0, 10.0, 10.0},
        LatLngRectBounderParam{"triangle_north_pole",
                               "POLYGON ((0 80, 120 80, -120 80, 0 80))",
                               -180.0, 80.0, 180.0, 90.0},
        LatLngRectBounderParam{"triangle_south_pole",
                               "POLYGON ((0 -80, -120 -80, 120 -80, 0 -80))",
                               -180.0, -90.0, 180.0, -80.0},

        // GeometryCollection (bounds span all component geometries)
        LatLngRectBounderParam{
            "geometrycollection",
            "GEOMETRYCOLLECTION (POINT (50 50), LINESTRING (0 0, 10 0), "
            "POLYGON ((0 0, 10 0, 5 10, 0 0)))",
            0.0, 0.0, 50.0, 50.0}

        ));

// Each shell needs its own containment reference. Also use the same vertex
// conversion for the reference and its edges when a pole ray touches a vertex.
TEST(LatLngRectBounderTest, MultipartShellsDoNotIncludePoles) {
  for (double x : {-140.99778, -99.3, 5.988658, 52.12345, 140.1}) {
    std::string x0 = std::to_string(x);
    std::string x1 = std::to_string(x + 1);
    std::string wkt = "MULTIPOLYGON (((" + x0 + " 40.2, " + x1 + " 40.1, " +
                      x1 + " 41.2, " + x0 + " 40.2)), ((0 0, 1 0, 0 1, 0 0)))";
    auto geom = TestGeometry::FromWKT(wkt);
    GeoArrowGeography geog;
    geog.Init(geom.geom());
    LatLngRectBounder bounder;
    bounder.Update(geog);
    auto bounds = bounder.Finish();
    EXPECT_FALSE(bounds.lng().is_full()) << wkt;
    EXPECT_NEAR(bounds.lat_lo().degrees(), 0, 1e-10) << wkt;
    EXPECT_NEAR(bounds.lat_hi().degrees(), 41.2, 1e-10) << wkt;
  }
}

// Test that Clear() resets state properly
TEST(LatLngRectBounderTest, ClearResetsState) {
  auto test_geom = TestGeometry::FromWKT("POINT (10 20)");
  GeoArrowGeography geog;
  geog.Init(test_geom.geom());

  LatLngRectBounder bounder;
  bounder.Clear();
  bounder.Update(geog);

  S2LatLngRect bounds1 = bounder.Finish();
  ASSERT_FALSE(bounds1.is_empty());

  // Clear and verify it's empty again
  bounder.Clear();
  S2LatLngRect bounds2 = bounder.Finish();
  EXPECT_TRUE(bounds2.is_empty());
}

// Test that multiple Update() calls accumulate bounds
TEST(LatLngRectBounderTest, AccumulatesBounds) {
  auto geom1 = TestGeometry::FromWKT("POINT (0 0)");
  auto geom2 = TestGeometry::FromWKT("POINT (10 20)");

  GeoArrowGeography geog1, geog2;
  geog1.Init(geom1.geom());
  geog2.Init(geom2.geom());

  LatLngRectBounder bounder;
  bounder.Clear();
  bounder.Update(geog1);
  bounder.Update(geog2);
  S2LatLngRect bounds = bounder.Finish();

  EXPECT_DOUBLE_EQ(bounds.lng_lo().degrees(), -2.5444437451708134e-14);
  EXPECT_DOUBLE_EQ(bounds.lat_lo().degrees(), -2.5444437451708134e-14);
  EXPECT_DOUBLE_EQ(bounds.lng_hi().degrees(), 10.000000000000025);
  EXPECT_DOUBLE_EQ(bounds.lat_hi().degrees(), 20.000000000000025);
}

// Test that ExpandByDistance expands bounds for a point
TEST(LatLngRectBounderTest, ExpandByDistancePoint) {
  auto test_geom = TestGeometry::FromWKT("POINT (0 0)");
  GeoArrowGeography geog;
  geog.Init(test_geom.geom());

  LatLngRectBounder bounder;
  bounder.Clear();
  bounder.Update(geog);

  // Expand by 1000 meters (~0.009 degrees at equator)
  bounder.ExpandByDistance(1000.0);
  S2LatLngRect bounds = bounder.Finish();

  // After expansion, bounds should be larger than the original point bounds
  EXPECT_LT(bounds.lat_lo().degrees(), -0.008);
  EXPECT_GT(bounds.lat_hi().degrees(), 0.008);
  EXPECT_LT(bounds.lng_lo().degrees(), -0.008);
  EXPECT_GT(bounds.lng_hi().degrees(), 0.008);
}

// Test that ExpandByDistanceWithRadius expands bounds using custom radius
TEST(LatLngRectBounderTest, ExpandByDistanceWithRadius) {
  auto test_geom = TestGeometry::FromWKT("POINT (0 0)");
  GeoArrowGeography geog;
  geog.Init(test_geom.geom());

  LatLngRectBounder bounder;
  bounder.Clear();
  bounder.Update(geog);

  // Use a custom radius (half of Earth's radius)
  // This should result in twice the angular expansion
  double half_earth_radius = S2Earth::RadiusMeters() / 2.0;
  bounder.ExpandByDistanceWithRadius(1000.0, half_earth_radius);
  S2LatLngRect bounds = bounder.Finish();

  // With half the radius, 1000 meters corresponds to twice the angle
  // So bounds should expand more than ExpandByDistance with 1000m
  EXPECT_LT(bounds.lat_lo().degrees(), -0.016);
  EXPECT_GT(bounds.lat_hi().degrees(), 0.016);
  EXPECT_LT(bounds.lng_lo().degrees(), -0.016);
  EXPECT_GT(bounds.lng_hi().degrees(), 0.016);
}

// Test that UpdateRect adds rectangle bounds
TEST(LatLngRectBounderTest, UpdateRect) {
  LatLngRectBounder bounder;
  bounder.Clear();

  // Add a rectangle (x_lo, y_lo, x_hi, y_hi) = (lng_lo, lat_lo, lng_hi, lat_hi)
  bounder.UpdateRect(-10.0, -20.0, 30.0, 40.0);
  S2LatLngRect bounds = bounder.Finish();

  EXPECT_DOUBLE_EQ(bounds.lng_lo().degrees(), -10.0);
  EXPECT_DOUBLE_EQ(bounds.lat_lo().degrees(), -20.0);
  EXPECT_DOUBLE_EQ(bounds.lng_hi().degrees(), 30.0);
  EXPECT_DOUBLE_EQ(bounds.lat_hi().degrees(), 40.0);
}

TEST(LatLngRectBounderTest, UpdateRectContainsInputDegrees) {
  LatLngRectBounder bounder;
  bounder.UpdateRect(3, -30, 30, -3);
  auto bounds = bounder.Finish();
  EXPECT_LE(bounds.lng_lo().degrees(), 3.0);
  EXPECT_LE(bounds.lat_lo().degrees(), -30.0);
  EXPECT_GE(bounds.lng_hi().degrees(), 30.0);
  EXPECT_GE(bounds.lat_hi().degrees(), -3.0);

  // The two endpoints of this almost-global interval map to the same radian.
  bounder.Clear();
  bounder.UpdateRect(30, -90, std::nextafter(30.0, 0.0), 90);
  EXPECT_TRUE(bounder.Finish().is_full());
}

TEST(LatLngRectBounderTest, UpdateRectPolarClosure) {
  LatLngRectBounder bounder;
  bounder.UpdateRect(0, 89, 0, 90);
  auto north_bounds = bounder.Finish();
  EXPECT_TRUE(north_bounds.lng().is_full());
  EXPECT_TRUE(north_bounds.Contains(S2LatLng::FromDegrees(90, 90)));

  bounder.Clear();
  bounder.UpdateRect(0, -90, 0, -89);
  auto south_bounds = bounder.Finish();
  EXPECT_TRUE(south_bounds.lng().is_full());
  EXPECT_TRUE(south_bounds.Contains(S2LatLng::FromDegrees(-90, 90)));
}

TEST(Coverings, SedonaUdfCellIdFromPointArray) {
  struct SedonaCScalarKernel kernel;
  s2geography::sedona_udf::CellIdFromPointKernel(&kernel);
  struct SedonaCScalarKernelImpl impl;
  ASSERT_NO_FATAL_FAILURE(
      TestInitKernel(&kernel, &impl, {ARROW_TYPE_WKB}, NANOARROW_TYPE_INT64));

  // Compute expected cell IDs
  S2CellId id_origin(S2LatLng::FromDegrees(0, 0).ToPoint());
  S2CellId id_point1(S2LatLng::FromDegrees(1, 0).ToPoint());

  nanoarrow::UniqueArray out_array;
  ASSERT_NO_FATAL_FAILURE(TestExecuteKernel(
      &impl, {ARROW_TYPE_WKB},
      {{"POINT (0 0)", "POINT (0 1)", "POINT EMPTY", std::nullopt}}, {},
      out_array.get()));
  impl.release(&impl);
  kernel.release(&kernel);

  // We use doubles to test as the expected value to simplify the signature of
  // TestResultArrow (even though it is usually dubious to do this type of
  // cast unchecked)
  ASSERT_NO_FATAL_FAILURE(TestResultArrow(
      out_array.get(), NANOARROW_TYPE_INT64,
      {static_cast<double>(id_origin.id()), static_cast<double>(id_point1.id()),
       std::nullopt, std::nullopt}));
}

TEST(Coverings, SedonaUdfCoveringCellIdsArray) {
  struct SedonaCScalarKernel kernel;
  s2geography::sedona_udf::CoveringCellIdsKernel(&kernel);
  struct SedonaCScalarKernelImpl impl;
  ASSERT_NO_FATAL_FAILURE(
      TestInitKernel(&kernel, &impl, {ARROW_TYPE_WKB}, NANOARROW_TYPE_LIST));

  // Linestring spanning ~100 degrees should require multiple cells
  nanoarrow::UniqueArray out_array;
  ASSERT_NO_FATAL_FAILURE(TestExecuteKernel(
      &impl, {ARROW_TYPE_WKB},
      {{"POINT (0 0)", "POINT (0 1)", "LINESTRING (0 0, 100 50)", "POINT EMPTY",
        std::nullopt}},
      {}, out_array.get()));

  // Check the list structure
  ASSERT_EQ(out_array->length, 5);
  ASSERT_EQ(out_array->n_children, 1);
  ASSERT_NE(out_array->buffers[1], nullptr);

  // Get offsets (int32 for NANOARROW_TYPE_LIST)
  auto* offsets = reinterpret_cast<const int32_t*>(out_array->buffers[1]);
  // Row 0: POINT (0 0) - should have 1 cell
  EXPECT_EQ(offsets[1] - offsets[0], 1);
  // Row 1: POINT (0 1) - should have 1 cell
  EXPECT_EQ(offsets[2] - offsets[1], 1);
  // Row 2: LINESTRING (0 0, 100 50) - should have max_cells
  int linestring_cells = offsets[3] - offsets[2];
  EXPECT_EQ(linestring_cells, 8);
  // Row 3: POINT EMPTY - should have 0 cells
  EXPECT_EQ(offsets[4] - offsets[3], 0);
  // Row 4: null - should have 0 cells
  EXPECT_EQ(offsets[5] - offsets[4], 0);

  // Check child array contains valid cell IDs
  auto* child = out_array->children[0];
  ASSERT_NE(child, nullptr);
  int total_cells = 1 + 1 + linestring_cells;
  EXPECT_EQ(child->length, total_cells);
  ASSERT_NE(child->buffers[1], nullptr);
  auto* cell_ids = reinterpret_cast<const int64_t*>(child->buffers[1]);

  // The point cell IDs should correspond to the input points
  S2CellId id0(cell_ids[0]);
  S2CellId id1(cell_ids[1]);

  S2CellId expected_id0(S2LatLng::FromDegrees(0, 0).ToPoint());
  S2CellId expected_id1(S2LatLng::FromDegrees(1, 0).ToPoint());
  EXPECT_EQ(id0, expected_id0);
  EXPECT_EQ(id1, expected_id1);

  impl.release(&impl);
  kernel.release(&kernel);
}

TEST(Coverings, SedonaUdfCoveringCellIdsOverloadsInit) {
  struct SedonaCScalarKernel kernel;
  struct SedonaCScalarKernelImpl impl;

  s2geography::sedona_udf::CoveringCellIdsMinLevelKernel(&kernel);
  ASSERT_NO_FATAL_FAILURE(TestInitKernel(&kernel, &impl,
                                         {ARROW_TYPE_WKB, NANOARROW_TYPE_INT32},
                                         NANOARROW_TYPE_LIST));
  impl.release(&impl);
  kernel.release(&kernel);

  s2geography::sedona_udf::CoveringCellIdsLevelRangeKernel(&kernel);
  ASSERT_NO_FATAL_FAILURE(TestInitKernel(
      &kernel, &impl,
      {ARROW_TYPE_WKB, NANOARROW_TYPE_INT32, NANOARROW_TYPE_INT32},
      NANOARROW_TYPE_LIST));
  impl.release(&impl);
  kernel.release(&kernel);

  s2geography::sedona_udf::CoveringCellIdsLevelRangeMaxCellsKernel(&kernel);
  ASSERT_NO_FATAL_FAILURE(
      TestInitKernel(&kernel, &impl,
                     {ARROW_TYPE_WKB, NANOARROW_TYPE_INT32,
                      NANOARROW_TYPE_INT32, NANOARROW_TYPE_INT32},
                     NANOARROW_TYPE_LIST));
  impl.release(&impl);
  kernel.release(&kernel);
}

TEST(Coverings, SedonaUdfCoveringCellIdsOptionsArray) {
  struct SedonaCScalarKernel kernel;
  s2geography::sedona_udf::CoveringCellIdsLevelRangeMaxCellsKernel(&kernel);
  struct SedonaCScalarKernelImpl impl;
  ASSERT_NO_FATAL_FAILURE(
      TestInitKernel(&kernel, &impl,
                     {ARROW_TYPE_WKB, NANOARROW_TYPE_INT32,
                      NANOARROW_TYPE_INT32, NANOARROW_TYPE_INT32},
                     NANOARROW_TYPE_LIST));

  nanoarrow::UniqueArray out_array;
  ASSERT_NO_FATAL_FAILURE(
      TestExecuteKernel(&impl,
                        {ARROW_TYPE_WKB, NANOARROW_TYPE_INT32,
                         NANOARROW_TYPE_INT32, NANOARROW_TYPE_INT32},
                        {{"LINESTRING (0 0, 1 1)", "POINT (0 0)"}},
                        {{10, 0}, {10, 10}, {32, 8}}, out_array.get()));
  impl.release(&impl);
  kernel.release(&kernel);

  ASSERT_EQ(out_array->length, 2);
  ASSERT_EQ(out_array->n_children, 1);
  auto* offsets = reinterpret_cast<const int32_t*>(out_array->buffers[1]);

  // Row 0: a fixed level-10 covering should produce only level-10 cells.
  EXPECT_GT(offsets[1] - offsets[0], 0);
  auto* child = out_array->children[0];
  ASSERT_NE(child, nullptr);
  ASSERT_NE(child->buffers[1], nullptr);
  auto* cell_ids = reinterpret_cast<const int64_t*>(child->buffers[1]);
  for (int64_t i = offsets[0]; i < offsets[1]; i++) {
    S2CellId id(static_cast<uint64_t>(cell_ids[i]));
    EXPECT_EQ(id.level(), 10);
  }

  // Row 1: constraining max_level for a point should return that parent cell.
  EXPECT_EQ(offsets[2] - offsets[1], 1);
  S2CellId actual_point_cell(static_cast<uint64_t>(cell_ids[offsets[1]]));
  S2CellId expected_point_cell(S2LatLng::FromDegrees(0, 0).ToPoint());
  EXPECT_EQ(actual_point_cell, expected_point_cell.parent(10));
}

TEST(Coverings, SedonaUdfCoveringCellIdsMaxCells) {
  struct SedonaCScalarKernel kernel;
  s2geography::sedona_udf::CoveringCellIdsLevelRangeMaxCellsKernel(&kernel);
  struct SedonaCScalarKernelImpl impl;
  ASSERT_NO_FATAL_FAILURE(
      TestInitKernel(&kernel, &impl,
                     {ARROW_TYPE_WKB, NANOARROW_TYPE_INT32,
                      NANOARROW_TYPE_INT32, NANOARROW_TYPE_INT32},
                     NANOARROW_TYPE_LIST));

  nanoarrow::UniqueArray out_array;
  ASSERT_NO_FATAL_FAILURE(TestExecuteKernel(
      &impl,
      {ARROW_TYPE_WKB, NANOARROW_TYPE_INT32, NANOARROW_TYPE_INT32,
       NANOARROW_TYPE_INT32},
      {{"LINESTRING (0 0, 100 50)"}}, {{0}, {30}, {2}}, out_array.get()));
  impl.release(&impl);
  kernel.release(&kernel);

  auto* offsets = reinterpret_cast<const int32_t*>(out_array->buffers[1]);
  EXPECT_LE(offsets[1] - offsets[0], 2);
}

TEST(Coverings, SedonaUdfCoveringCellIdsMaxCellsOverflow) {
  struct SedonaCScalarKernel kernel;
  s2geography::sedona_udf::CoveringCellIdsLevelRangeMaxCellsKernel(&kernel);
  struct SedonaCScalarKernelImpl impl;
  ASSERT_NO_FATAL_FAILURE(
      TestInitKernel(&kernel, &impl,
                     {ARROW_TYPE_WKB, NANOARROW_TYPE_INT32,
                      NANOARROW_TYPE_INT32, NANOARROW_TYPE_UINT64},
                     NANOARROW_TYPE_LIST));

  auto geog = ArgWkb({"LINESTRING (0 0, 100 50)"});
  auto min_level = ArgArrow(NANOARROW_TYPE_INT32, {0});
  auto max_level = ArgArrow(NANOARROW_TYPE_INT32, {30});

  nanoarrow::UniqueArray max_cells;
  NANOARROW_THROW_NOT_OK(
      ArrowArrayInitFromType(max_cells.get(), NANOARROW_TYPE_UINT64));
  NANOARROW_THROW_NOT_OK(ArrowArrayStartAppending(max_cells.get()));
  NANOARROW_THROW_NOT_OK(ArrowArrayAppendUInt(
      max_cells.get(),
      static_cast<uint64_t>(std::numeric_limits<int>::max()) + 1));
  NANOARROW_THROW_NOT_OK(
      ArrowArrayFinishBuildingDefault(max_cells.get(), nullptr));

  std::vector<struct ArrowArray*> args = {geog.get(), min_level.get(),
                                          max_level.get(), max_cells.get()};
  nanoarrow::UniqueArray out_array;
  EXPECT_NE(impl.execute(&impl, args.data(), args.size(), 1, out_array.get()),
            0);
  EXPECT_STREQ(impl.get_last_error(&impl),
               "max_cells must be less than or equal to 2147483647");

  impl.release(&impl);
  kernel.release(&kernel);
}

TEST(Coverings, SedonaUdfBoundingBox) {
  struct SedonaCScalarKernel kernel;
  s2geography::sedona_udf::BoundingBoxKernel(&kernel);
  struct SedonaCScalarKernelImpl impl;
  ASSERT_NO_FATAL_FAILURE(
      TestInitKernel(&kernel, &impl, {ARROW_TYPE_WKB}, NANOARROW_TYPE_STRUCT));

  nanoarrow::UniqueArray out_array;
  ASSERT_NO_FATAL_FAILURE(
      TestExecuteKernel(&impl, {ARROW_TYPE_WKB},
                        {{"POINT (0 0)", "MULTIPOINT ((-10 -20), (30 40))",
                          "POINT EMPTY", std::nullopt}},
                        {}, out_array.get()));

  // Check the struct has 4 rows and 4 children (xmin, ymin, xmax, ymax)
  ASSERT_EQ(out_array->length, 4);
  ASSERT_EQ(out_array->n_children, 4);

  // For struct output, nulls are at the struct level, not in children.
  ASSERT_NE(out_array->buffers[0], nullptr);  // validity bitmap should exist
  auto* validity = static_cast<const uint8_t*>(out_array->buffers[0]);
  EXPECT_TRUE(ArrowBitGet(validity, 0));
  EXPECT_TRUE(ArrowBitGet(validity, 1));
  EXPECT_FALSE(ArrowBitGet(validity, 2));
  EXPECT_FALSE(ArrowBitGet(validity, 3));

  // Test children values for non-null rows using TestResultArrow
  // Note: Children have placeholder values (0.0) for null struct rows,
  // so we only check the non-null rows' values
  // Child 0: xmin
  ASSERT_NO_FATAL_FAILURE(TestResultArrow(
      out_array->children[0], NANOARROW_TYPE_DOUBLE,
      {-2.5444437451708134e-14, -10.000000000000025, 0.0, 0.0}));
  // Child 1: ymin
  ASSERT_NO_FATAL_FAILURE(TestResultArrow(
      out_array->children[1], NANOARROW_TYPE_DOUBLE,
      {-2.5444437451708134e-14, -20.000000000000025, 0.0, 0.0}));
  // Child 2: xmax
  ASSERT_NO_FATAL_FAILURE(
      TestResultArrow(out_array->children[2], NANOARROW_TYPE_DOUBLE,
                      {2.5444437451708134e-14, 30.000000000000025, 0.0, 0.0}));
  // Child 3: ymax
  ASSERT_NO_FATAL_FAILURE(
      TestResultArrow(out_array->children[3], NANOARROW_TYPE_DOUBLE,
                      {2.5444437451708134e-14, 40.000000000000025, 0.0, 0.0}));

  impl.release(&impl);
  kernel.release(&kernel);
}
