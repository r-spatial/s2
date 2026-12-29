#pragma once

#include <s2/mutable_s2shape_index.h>
#include <s2/s2latlng.h>
#include <s2/s2shape.h>
#include <s2/s2shape_index.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

#include "s2geography/geoarrow-geography_util.h"

namespace s2geography {

/// \defgroup geoarrow-shapes GeoArrow S2Shape implementations
/// \brief S2Shape implementations backed by GeoArrowGeometryView
///
/// These classes provide lightweight S2Shape wrappers around
/// GeoArrowGeometryView, allowing direct use of GeoArrow-encoded geometry
/// (e.g., WKB buffers) in S2 spatial indexes without copying vertex data
/// into S2-native types. Each shape is only valid for the lifetime of the
/// underlying data pointed to by the wrapped GeoArrowGeometryView.
///
/// These structures are intended to be reused: the `Init()` method can be
/// called again once any derivative data structure is no longer needed. Using
/// this pattern should effectively reuse internal scratch space allocated
/// during initialization.
///
/// @{

/// \brief Point S2Shape implementation backed by a GeoArrowGeometryView
///
/// This shape represents zero or more points and can be initialized
/// from a POINT or MULTPOINT. It is based on the S2PointVectorShape.
/// The shape is only valid for the lifetime of the data pointed to
/// by the wrapped GeoArrowGeometryView (e.g., the WKB buffer containing
/// points).
class GeoArrowPointShape : public S2Shape {
 public:
  static constexpr TypeTag kTypeTag = 48492;

  /// \brief Create an empty point shape representing zero points
  GeoArrowPointShape() = default;

  /// \brief Convenience constructor that initializes a point shape
  ///
  /// Throws if geom neither a POINT nor a MULTIPOINT, or is a MULTIPOINT
  /// that contains EMPTY children.
  explicit GeoArrowPointShape(struct GeoArrowGeometryView geom);

  GeoArrowGeom geom() const { return geom_; }

  /// \brief Reset internal state such that this shape represents zero edges
  void Clear();

  /// \brief (Re)Initialize an existing shape
  ///
  /// Throws if geom neither a POINT nor a MULTIPOINT, or is a MULTIPOINT
  /// that contains EMPTY children.
  void Init(struct GeoArrowGeometryView geom);

  /// \brief Return the coordinate dimensions (e.g., XY, XYZ, XYM, or XYZM)
  ///
  /// The returned values match the integer constants in the GeoArrow header.
  uint8_t dimensions() const;

  int num_vertices() const;
  S2Point vertex(int v) const;
  internal::GeoArrowVertex native_vertex(int v) const;

  int num_edges() const override;
  Edge edge(int e) const override;
  int dimension() const override;
  ReferencePoint GetReferencePoint() const override;
  int num_chains() const override;
  Chain chain(int i) const override;
  Edge chain_edge(int i, int j) const override;
  ChainPosition chain_position(int e) const override;
  TypeTag type_tag() const override;

  /// \brief Extract a native edge with a given identifier
  ///
  /// Unlike edge(), the native edge is a faithful representation of the source
  /// (e.g., does not drop ZM information or roundtrip lon/lat values to
  /// S2Point space)
  internal::GeoArrowEdge native_edge(int e) const;

  /// \brief Extract a native edge within a chain
  internal::GeoArrowEdge native_chain_edge(int i, int j) const;

  /// \brief Return the extra memory used by this instance beyond size_of()
  size_t MemUsed() { return 0; }

 private:
  GeoArrowGeom geom_;
  uint8_t dimensions_{GEOARROW_DIMENSIONS_XY};
};

/// \brief Linestring S2Shape implementation backed by a GeoArrowGeometryView
///
/// This shape represents zero or more linestrings and can be initialized
/// from a LINESTRING or MULTILINESTRING. It is based on the S2LaxPolylineShape.
/// The shape is only valid for the lifetime of the data pointed to
/// by the wrapped GeoArrowGeometryView (e.g., the WKB buffer containing
/// LINESTRING/MULTILINESTRING geometries).
class GeoArrowLaxPolylineShape : public S2Shape {
 public:
  static constexpr TypeTag kTypeTag = 48493;

  /// \brief Create an empty polyline shape containing zero polylines
  GeoArrowLaxPolylineShape() { num_edges_.push_back(0); }

  /// \brief Convenience constructor that initializes a linestring shape
  ///
  /// Throws if geom neither a LINESTRING nor a MULTILINESTRING.
  explicit GeoArrowLaxPolylineShape(struct GeoArrowGeometryView geom);

  GeoArrowGeom geom() const { return geom_; }

  /// \brief Reset internal state such that this shape represents zero edges
  void Clear();

  /// \brief (Re)initialize an existing linestring shape
  ///
  /// Throws if geom neither a LINESTRING nor a MULTILINESTRING.
  void Init(struct GeoArrowGeometryView geom);

  /// \brief Return the coordinate dimensions (e.g., XY, XYZ, XYM, or XYZM)
  ///
  /// The returned values match the integer constants in the GeoArrow header.
  uint8_t dimensions() const;

  int num_edges() const override;
  Edge edge(int e) const override;
  int dimension() const override;
  ReferencePoint GetReferencePoint() const override;
  int num_chains() const override;
  Chain chain(int i) const override;
  Edge chain_edge(int i, int j) const override;
  ChainPosition chain_position(int e) const override;
  TypeTag type_tag() const override;

  /// \brief Extract a native edge with a given identifier
  ///
  /// Unlike edge(), the native edge is a faithful representation of the source
  /// (e.g., does not drop ZM information or roundtrip lon/lat values to
  /// S2Point space)
  internal::GeoArrowEdge native_edge(int e) const;

  /// \brief Extract a native edge within a chain
  internal::GeoArrowEdge native_chain_edge(int i, int j) const;

  /// \brief Return the extra memory used by this instance beyond size_of()
  size_t MemUsed() { return num_edges_.capacity() * sizeof(int); }

 private:
  GeoArrowGeom geom_{};
  int num_chains_{};
  std::vector<int> num_edges_;
  uint8_t dimensions_{GEOARROW_DIMENSIONS_XY};
};

/// \brief Polygon S2Shape implementation backed by a GeoArrowGeometryView
///
/// This shape represents zero or more polygons and can be initialized
/// from a POLYGON or MULTIPOLYGON. It is based on the S2LaxPolygonShape.
/// The shape is only valid for the lifetime of the data pointed to
/// by the wrapped GeoArrowGeometryView (e.g., the WKB buffer containing
/// polygons).
///
/// Like the S2LaxPolygonShape, this class depends on the rings being
/// oriented. Use NormalizeOrientation() after Init() for input where the
/// winding order might be invalid; this ensures that "shell"s are oriented
/// counterclockwise and "holes" are oriented clockwise. This check may be
/// expensive.
///
/// Note that S2's internal representation of a polygon is substantially
/// different than the simple features idiom. Briefly, polygons are composed
/// of zero or more "loops" whose vertex order defines which points are
/// contained by the loop. The NormalizeOrientation() helper is intended to
/// bridge these two idioms.
class GeoArrowLaxPolygonShape : public S2Shape {
 public:
  static constexpr TypeTag kTypeTag = 48494;

  /// \brief Create an empty polygon shape containing zero loops
  GeoArrowLaxPolygonShape() { num_edges_.push_back(0); }

  /// \brief Convenience constructor that initializes a polygon shape
  ///
  /// Throws if geometry is not a POLYGON or MULTIPOLYGON.
  explicit GeoArrowLaxPolygonShape(struct GeoArrowGeometryView geom);

  GeoArrowGeom geom() const { return geom_; }

  /// \brief Reset internal state such that this shape represents zero edges
  void Clear();

  /// \brief (Re)initialize a polygon shape
  ///
  /// Throws if geometry is not a POLYGON or MULTIPOLYGON.
  void Init(struct GeoArrowGeometryView geom);

  /// \brief Update loop orientations to ensure that "shell"s are wound
  /// counterclockwise and "hole"s are wound clockwise.
  ///
  /// The "shell" or "hole" of each loop is derived from its position
  /// within each input POLYGON, where the first child ring is considered a
  /// shell and subsequent child rings are considered holes.
  ///
  /// This does not modify the input geometry nodes nor does it force a copy
  /// of the data (but may force a copy of the entire GeoArrowGeometryNode
  /// array).
  void NormalizeOrientation();

  /// \brief Return the coordinate dimensions (e.g., XY, XYZ, XYM, or XYZM)
  ///
  /// The returned values match the integer constants in the GeoArrow header.
  uint8_t dimensions() const;

  int num_edges() const override;
  Edge edge(int e) const override;
  int dimension() const override;
  ReferencePoint GetReferencePoint() const override;
  int num_chains() const override;
  Chain chain(int i) const override;
  Edge chain_edge(int i, int j) const override;
  ChainPosition chain_position(int e) const override;
  TypeTag type_tag() const override;

  /// \brief Extract a native edge with a given identifier
  ///
  /// Unlike edge(), the native edge is a faithful representation of the source
  /// (e.g., does not drop ZM information or roundtrip lon/lat values to
  /// S2Point space).
  ///
  /// Note that for polygons specifically, this will correctly refer to the
  /// source edge but that the source edge may have been reoriented when
  /// constructing the shape to ensure consistent winding order.
  internal::GeoArrowEdge native_edge(int e) const;

  /// \brief Extract a native edge within a chain
  internal::GeoArrowEdge native_chain_edge(int i, int j) const;

  /// \brief Check containment using a brute force edge crossing approach
  ///
  /// This may be faster for polygons with a small number of edges.
  bool BruteForceContains(const S2Point& pt) const;

  /// \brief Check containment using a brute force edge crossing approach and a
  /// custom reference point
  ///
  /// This may be used to avoid calling GetReferencePoint() more than once, or
  /// by using outside information to calculate it. Note that if the reference
  /// point is known, there is no need to call NormalizeOrientation() (i.e., the
  /// orientation is only used to obtain the reference point).
  bool BruteForceContains(const S2Point& pt,
                          const S2Shape::ReferencePoint& reference) const;

  /// \brief Return the extra memory used by this instance beyond size_of()
  size_t MemUsed() {
    return num_edges_.capacity() * sizeof(int) +
           loops_.capacity() * sizeof(struct GeoArrowGeometryNode) +
           point_scratch_.capacity() * sizeof(struct GeoArrowGeometryNode);
  }

 private:
  GeoArrowGeom geom_{};
  int num_loops_{};
  // Cumulative edge counts per loop: num_edges_[0] = 0,
  // num_edges_[i+1] = total edges in loops 0..i
  std::vector<int> num_edges_;
  // Owned loops for O(1) lookup
  std::vector<struct GeoArrowGeometryNode> loops_;
  std::vector<S2Point> point_scratch_;
  uint8_t dimensions_{GEOARROW_DIMENSIONS_XY};
};

/// \brief Reusable Geography-like wrapper around a GeoArrowGeometryNode
///
/// This class is conceptually a union of zero or more of the
/// GeoArrowPointShape, GeoArrowLaxPolylineShape, and/or the
/// GeoArrowLaxPolygonShape. It is not currently a subclass of Geography because
/// it intentionally defers creating its index and provides a few other features
/// specifically targeted at rapid iteration over many GeoArrowGeometryViews
/// (this makes it difficult to comply with the const requirements of the
/// Geography which aren't necessary here).
class GeoArrowGeography {
 public:
  /// \brief Create an empty geography
  GeoArrowGeography() = default;

  GeoArrowGeography(const GeoArrowGeography&) = delete;
  GeoArrowGeography& operator=(const GeoArrowGeography&) = delete;
  GeoArrowGeography(GeoArrowGeography&& other);
  GeoArrowGeography& operator=(GeoArrowGeography&& other);

  /// \brief (Re)Initialize this Geography from a GeoArrowGeometryView
  ///
  /// If this view contains polygons, the internals will ensure that shells are
  /// treated as shells and holes are treated as holes regardless of winding
  /// direction.
  void Init(struct GeoArrowGeometryView geom);

  /// \brief (Re)Initialize this Geography from a GeoArrowGeometryView
  ///
  /// If this view contains polygons, the internals will assume that the winding
  /// order is the sole determinant of containment.
  void InitOriented(struct GeoArrowGeometryView geom);

  /// \brief A collection of cells that completely cover this geography
  ///
  /// The returned cells are normalized and may be used directly with
  /// S2CellUnion utilities to check potential containment. This is lazily
  /// computed and may incur building an index. For small point or multipoint
  /// geographies this will not incur the cost of building an index.
  const std::vector<S2CellId>& Covering() const;

  /// \brief Return a S2ShapeIndex representation of this geography
  ///
  /// This index is lazy: it will not be created until potentially this call,
  /// and will not be built until it is queried (see MutableS2ShapeIndex). Note
  /// that building an index of a small geography is comparatively very costly
  /// to brute force iteration if that is an option for a given algorithm.
  const S2ShapeIndex& ShapeIndex() const;

  /// \brief Return a Region representation of this geography
  ///
  /// This region is lazy: it will not be created until potentially this call.
  /// For (single) point geographies the implementation avoids creating or
  /// building an index.
  std::unique_ptr<S2Region> Region() const;

  /// \brief Return true if the internal index has not yet been built
  bool is_unindexed() const {
    if (indexed_.load(std::memory_order_acquire)) {
      return !index_ || !index_->is_fresh();
    } else {
      return true;
    }
  }

  /// \brief Force building the internal index
  void ForceBuildIndex() {
    InitIndex();
    if (index_) index_->ForceBuild();
  }

  /// \brief If this geography represents a single point, compute and return it
  ///
  /// This allows callers to use potentially much faster implementations of
  /// various algorithms that take an S2Point.
  std::optional<S2Point> Point() const;

  /// \brief Returns true if this geography has no edges
  bool is_empty() const;

  /// \brief Returns the input geometry type
  ///
  /// This may be used to more accurately propagate the input geometry type to
  /// the output for operations that require it.
  uint8_t geometry_type() const;

  /// \brief Returns the coordinate dimensions (e.g., XY, XYZ, XYM, XYZM)
  ///
  /// For geometries with mixed dimension components (e.g., GEOMETRYCOLLECTION
  /// (POINT Z (...))) this may give unpredictable results; however, is
  /// guaranteed to be consistent for consistently annotated input.
  uint8_t dimensions() const;

  /// \brief Returns the dimension (0 for point, 1 for linestring, 2 for
  /// polygon), or -1 for geometry collections
  ///
  /// This version is closest to the concept of S2Shape::dimension() with the
  /// addition of -1 for geometry collections (which can't be represented by
  /// a single S2Shape).
  int dimension() const;

  /// \brief Returns the maximum dimension (0 for point, 1 for linestring, 2 for
  /// polygon, -1 for the empty geometry collection).
  ///
  /// This version is the output of ST_Dimension(), which returns the greatest
  /// dimension of the output. This value affects some outputs (e.g., return
  /// type of the empty intersection).
  int max_dimension() const;

  /// \brief Returns the total number of edges of all shapes in this geography
  int num_edges() const;

  /// \brief The number of shapes
  ///
  /// This is usually one (exactly one of the point, line, or polygon shape
  /// classes) but may be higher for geometrycollections.
  int num_shapes() const;

  /// \brief Retrieve a shape
  const S2Shape* Shape(int id) const;

  /// \brief S2Shape containing all points in this geography
  ///
  /// This may be accessed even if the underlying geometry is non-point
  /// (will represent a point shape with zero vertices).
  const GeoArrowPointShape* points() const;

  /// \brief S2Shape containing all linestrings in this geography
  ///
  /// This may be accessed even if the underlying geometry is non-linestring
  /// (will represent a linestring shape with zero chains).
  const GeoArrowLaxPolylineShape* lines() const;

  /// \brief S2Shape containing all polygons in this geography
  ///
  /// This may be accessed even if the underlying geometry is non-polygon
  /// (will represent a polygon with zero chains).
  const GeoArrowLaxPolygonShape* polygons() const;

  const GeoArrowGeometryView geom() const { return geom_; }

  /// \brief Visit all vertices in this geography
  template <typename Visit>
  bool VisitVertices(Visit&& visit) const {
    if (!points()->geom().VisitChains(
            [&](GeoArrowChain chain) { return chain.VisitVertices(visit); }))
      return false;
    if (!lines()->geom().VisitChains(
            [&](GeoArrowChain chain) { return chain.VisitVertices(visit); }))
      return false;
    if (!polygons()->geom().VisitChains(
            [&](GeoArrowChain chain) { return chain.VisitVertices(visit); }))
      return false;
    return true;
  }

  /// \brief Visit all edges in this geography excepting points
  ///
  /// Unlike VisitEdges(), which includes points as degenerate edges,
  /// this version omits degenerate point edges completely. (Note that
  /// degenerate edges still may exist in questionably valid linestring
  /// and/or polygon input).
  template <typename Visit>
  bool VisitNonPointEdges(Visit&& visit) const {
    if (!lines()->geom().VisitEdges(visit)) return false;
    if (!polygons()->geom().VisitEdges(visit)) return false;
    return true;
  }

  /// \brief Visit all edges in this geography
  ///
  /// Note that for point geometries, "edges" are degenerate (start and end
  /// point are identical), consistent with how edges are iterated over in an
  /// S2Shape.
  template <typename Visit>
  bool VisitEdges(Visit&& visit) const {
    if (!points()->geom().VisitVertices([&](S2Point v) {
          S2Shape::Edge e{v, v};
          return visit(e);
        }))
      return false;
    if (!lines()->geom().VisitEdges(visit)) return false;
    if (!polygons()->geom().VisitEdges(visit)) return false;
    return true;
  }

  /// \brief Resolve a shape_id/edge_id pair
  ///
  /// Given an edge identifier derived from a sequential visit of all edges
  /// (e.g., VisitEdges()), derive a shape_id/edge_id pair. This is to support
  /// brute force shortcuts that give identical information as what would be
  /// derived from obtaining an edge from an S2ShapeIndex.
  std::pair<int, int> ResolveGlobalEdgeId(int global_edge_id) const;

  /// \brief Resolve the source edge given a shape_id and edge_id
  ///
  /// This is useful to reconstruct ZM information after querying a shape index
  /// for an edge.
  internal::GeoArrowEdge native_edge(int shape_id, int edge_id) const;

  /// \brief Return the memory used by this instance
  size_t MemUsed() {
    size_t mem = sizeof(GeoArrowGeography) + points_.MemUsed();
    if (lines_) mem += sizeof(GeoArrowLaxPolylineShape) + lines_->MemUsed();
    if (polygons_)
      mem += sizeof(GeoArrowLaxPolygonShape) + polygons_->MemUsed();
    mem += collection_nodes_.capacity() * sizeof(struct GeoArrowGeometryNode);
    mem += covering_.capacity() * sizeof(S2CellId);
    if (index_) mem += index_->SpaceUsed();
    return mem;
  }

 private:
  struct GeoArrowGeometryView geom_{};
  GeoArrowPointShape points_;
  std::unique_ptr<GeoArrowLaxPolylineShape> lines_;
  std::unique_ptr<GeoArrowLaxPolygonShape> polygons_;
  std::vector<struct GeoArrowGeometryNode> collection_nodes_;
  mutable std::unique_ptr<MutableS2ShapeIndex> index_;
  mutable std::vector<S2CellId> covering_;
  mutable std::mutex index_mutex_;
  mutable std::atomic<bool> indexed_{false};

  void InitIndex() const;
};

/// @}

}  // namespace s2geography
