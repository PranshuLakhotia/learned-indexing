# ALEX and PGM-Index Technical Analysis Transcript

**Session ID**: bae542f7-7c33-4c64-b8f0-117e75a6da8f

**Branch**: da-tree-dynamic

**Model**: Claude Opus 4.5

**Date**: 2026-02-02

**Topic**: Deep analysis of ALEX (Microsoft) and PGM-Index learned index implementations

---

## Table of Contents

1. [Tool Calls and Web Fetches](#tool-calls)
2. [Code Analysis from ALEX](#alex-analysis)
3. [Comprehensive ALEX Technical Analysis](#alex-full-analysis)
4. [Comprehensive PGM-Index Technical Analysis](#pgm-full-analysis)

---

## Tool Calls and Web Fetches {#tool-calls}

### Fetch 1

**URL**: `https://raw.githubusercontent.com/microsoft/ALEX/master/src/core/alex_nodes.h`

**Request**: Return the complete code for the following AlexDataNode methods: catastrophic_cost(), significant_cost_deviation(), reset_stats(), frac_inserts(), and any methods related to cost computation or staleness detection. Also return the erase/delete methods. Return every line of code verbatim.

---

### Fetch 2

**URL**: `https://raw.githubusercontent.com/microsoft/ALEX/master/src/core/alex_nodes.h`

**Request**: Find and return only the complete function bodies for: catastrophic_cost, significant_cost_deviation, reset_stats, frac_inserts, empirical_cost, and shift_threshold, num_keys_in_range methods from AlexDataNode. Return full code.

---

### Fetch 3

**URL**: `https://raw.githubusercontent.com/microsoft/ALEX/master/src/core/alex_nodes.h`

**Request**: Return the AlexDataNode cost and staleness methods: catastrophic_cost, significant_cost_deviation, reset_stats, frac_inserts, empirical_cost methods. Code only please.

---

### Fetch 4

**URL**: `https://raw.githubusercontent.com/microsoft/ALEX/master/src/core/alex_nodes.h`

**Request**: Return the AlexDataNode methods: shifts_per_insert, exp_search_iterations_per_operation, find_insert_position, get_next_filled_position, initialize, erase_one, erase, erase_one_at, erase_range. Code only please.

---

### Fetch 5

**URL**: `https://raw.githubusercontent.com/microsoft/ALEX/master/src/core/alex.h`

**Request**: Return the complete code for: get_leaf (both versions), expand_root, should_expand_right, should_expand_left, bulk_load_node, update_superroot_key_domain, and create_superroot methods. Also return the merge method if present. Complete code, every line.

---

### Fetch 6

**URL**: `https://raw.githubusercontent.com/microsoft/ALEX/master/src/core/alex.h`

**Request**: Return the complete code for the expand_root method and the best_split_propagation method from the Alex class. Code only please.

---

## Code Analysis Results {#alex-analysis}

### Code Snippet 1

```cpp
// Whether empirical cost deviates significantly from expected cost
// Also returns false if empirical cost is sufficiently low and is not worth
// splitting
inline bool significant_cost_deviation() const {
  double emp_cost = empirical_cost();
  return this->model_.a_ != 0 && emp_cost > kNodeLookupsWeight && emp_cost > 1.5 * this->cost_;
}

// Returns true if cost is catastrophically high and we want to force a split
// The heuristic for this is if the number of shifts per insert (expected or
// empirical) is over 100
inline bool catastrophic_cost() const {
  return this->model_.a_ != 0 && shifts_per_insert() > 100 || expected_avg_shifts_ > 100;
}

void reset_stats() {
  num_shifts_ = 0;
  num_exp_search_iterations_ = 0;
  num_lookups_ = 0;
  num_inserts_ = 0;
  num_resizes_ = 0;
}

// Empirical fraction of operations (either lookup or insert) that are inserts
double frac_inserts() const {
  int num_ops = num_inserts_ + num_lookups_;
  if (num_ops == 0) {
    return 0;  // if no operations, assume no inserts
  }
  return static_cast<double>(num_inserts_) / (num_inserts_ + num_lookups_);
}

double empirical_cost() const {
  if (num_inserts_ + num_lookups_ == 0) {
    return 0;
  }
  double frac_inserts =
      static_cast<double>(num_inserts_) / (num_inserts_ + num_lookups_);
  return kExpSearchIterationsWeight * exp_search_iterations_per_operation() +
         kShiftsWeight * shifts_per_insert() * frac_inserts;
}
```

---

### Code Snippet 2

```cpp
// Empirical average number of shifts per insert
double shifts_per_insert() const {
  if (num_inserts_ == 0) {
    return 0;
  }
  return num_shifts_ / static_cast<double>(num_inserts_);
}

// Empirical average number of exponential search iterations per operation
double exp_search_iterations_per_operation() const {
  if (num_inserts_ + num_lookups_ == 0) {
    return 0;
  }
  return num_exp_search_iterations_ /
         static_cast<double>(num_inserts_ + num_lookups_);
}

// Finds position to insert a key.
std::pair<int, int> find_insert_position(const T& key) {
  int predicted_pos = predict_position(key);
  int pos = exponential_search_upper_bound(predicted_pos, key);
  if (predicted_pos <= pos || check_exists(pos)) {
    return {pos, pos};
  } else {
    return {std::min(predicted_pos, get_next_filled_position(pos, true) - 1),
            pos};
  }
}

// Starting from a position, return the first position that is not a gap
int get_next_filled_position(int pos, bool exclusive) const {
  if (exclusive) {
    pos++;
    if (pos == data_capacity_) {
      return data_capacity_;
    }
  }

  int curBitmapIdx = pos >> 6;
  uint64_t curBitmapData = bitmap_[curBitmapIdx];
  int bit_pos = pos - (curBitmapIdx << 6);
  curBitmapData &= ~((1ULL << (bit_pos)) - 1);

  while (curBitmapData == 0) {
    curBitmapIdx++;
    if (curBitmapIdx >= bitmap_size_) {
      return data_capacity_;
    }
    curBitmapData = bitmap_[curBitmapIdx];
  }
  uint64_t bit = extract_rightmost_one(curBitmapData);
  return get_offset(curBitmapIdx, bit);
}

// Initalize key/payload/bitmap arrays and relevant metadata
void initialize(int num_keys, double density) {
  num_keys_ = num_keys;
  data_capacity_ =
      std::max(static_cast<int>(num_keys / density), num_keys + 1);
  bitmap_size_ = static_cast<size_t>(std::ceil(data_capacity_ / 64.));
  bitmap_ = new (bitmap_allocator().allocate(bitmap_size_))
      uint64_t[bitmap_size_]();
#if ALEX_DATA_NODE_SEP_ARRAYS
  key_slots_ =
      new (key_allocator().allocate(data_capacity_)) T[data_capacity_];
  payload_slots_ =
      new (payload_allocator().allocate(data_capacity_)) P[data_capacity_];
#else
  data_slots_ =
      new (value_allocator().allocate(data_capacity_)) V[data_capacity];
#endif
}

// Erase the left-most key with the input value
int erase_one(const T& key) {
  int pos = find_lower(key);
  if (pos == data_capacity_ || !key_equal(ALEX_DATA_NODE_KEY_AT(pos), key))
    return 0;
  erase_one_at(pos);
  return 1;
}

// Erase the key at the given position
void erase_one_at(int pos) {
  T next_key;
  if (pos == data_capacity_ - 1) {
    next_key = kEndSentinel_;
  } else {
    next_key = ALEX_DATA_NODE_KEY_AT(pos + 1);
  }
  ALEX_DATA_NODE_KEY_AT(pos) = next_key;
  unset_bit(pos);
  pos--;

  while (pos >= 0 && !check_exists(pos)) {
    ALEX_DATA_NODE_KEY_AT(pos) = next_key;
    pos--;
  }

  num_keys_--;

  if (num_keys_ < contraction_threshold_) {
    resize(kMaxDensity_);
    num_resizes_++;
  }
}

// Erase all keys with the input value
int erase(const T& key) {
  int pos = upper_bound(key);
  if (pos == 0 || !key_equal(ALEX_DATA_NODE_KEY_AT(pos - 1), key)) return 0;

  int num_erased = 0;
  T next_key;
  if (pos == data_capacity_) {
    next_key = kEndSentinel_;
  } else {
    next_key = ALEX_DATA_NODE_KEY_AT(pos);
  }
  pos--;
  while (pos >= 0 && key_equal(ALEX_DATA_NODE_KEY_AT(pos), key)) {
    ALEX_DATA_NODE_KEY_AT(pos) = next_key;
    num_erased += check_exists(pos);
    unset_bit(pos);
    pos--;
  }

  num_keys_ -= num_erased;

  if (num_keys_ < contraction_threshold_) {
    resize(kMaxDensity_);
    num_resizes_++;
  }
  return num_erased;
}

// Erase keys with value between start key (inclusive) and end key.
int erase_range(T start_key, T end_key, bool end_key_inclusive = false) {
  int pos;
  if (end_key_inclusive) {
    pos = upper_bound(end_key);
  } else {
    pos = lower_bound(end_key);
  }

  if (pos == 0) return 0;

  int num_erased = 0;
  T next_key;
  if (pos == data_capacity_) {
    next_key = kEndSentinel_;
  } else {
    next_key = ALEX_DATA_NODE_KEY_AT(pos);
  }
  pos--;
  while (pos >= 0 &&
         key_greaterequal(ALEX_DATA_NODE_KEY_AT(pos), start_key)) {
    ALEX_DATA_NODE_KEY_AT(pos) = next_key;
    num_erased += check_exists(pos);
    unset_bit(pos);
    pos--;
  }

  num_keys_ -= num_erased;

  if (num_keys_ < contraction_threshold_) {
    resize(kMaxDensity_);
    num_resizes_++;
  }
  return num_erased;
}
```

---

### Code Snippet 3

I'll provide the complete code for the requested methods from the ALEX implementation.

```cpp
// get_leaf - SAFE_LOOKUP version
#if ALEX_SAFE_LOOKUP
forceinline data_node_type* get_leaf(
    T key, std::vector<TraversalNode>* traversal_path = nullptr) const {
  if (traversal_path) {
    traversal_path->push_back({superroot_, 0});
  }
  AlexNode<T, P>* cur = root_node_;
  if (cur->is_leaf_) {
    return static_cast<data_node_type*>(cur);
  }

  while (true) {
    auto node = static_cast<model_node_type*>(cur);
    double bucketID_prediction = node->model_.predict_double(key);
    int bucketID = static_cast<int>(bucketID_prediction);
    bucketID =
        std::min<int>(std::max<int>(bucketID, 0), node->num_children_ - 1);
    if (traversal_path) {
      traversal_path->push_back({node, bucketID});
    }
    cur = node->children_[bucketID];
    if (cur->is_leaf_) {
      stats_.num_node_lookups += cur->level_;
      auto leaf = static_cast<data_node_type*>(cur);
      int bucketID_prediction_rounded =
          static_cast<int>(bucketID_prediction + 0.5);
      double tolerance =
          10 * std::numeric_limits<double>::epsilon() * bucketID_prediction;
      if (std::abs(bucketID_prediction - bucketID_prediction_rounded) <=
          tolerance) {
        if (bucketID_prediction_rounded <= bucketID_prediction) {
          if (leaf->prev_leaf_ && leaf->prev_leaf_->last_key() >= key) {
            if (traversal_path) {
              correct_traversal_path(leaf, *traversal_path, true);
            }
            return leaf->prev_leaf_;
          }
        } else {
          if (leaf->next_leaf_ && leaf->next_leaf_->first_key() <= key) {
            if (traversal_path) {
              correct_traversal_path(leaf, *traversal_path, false);
            }
            return leaf->next_leaf_;
          }
        }
      }
      return leaf;
    }
  }
}
#else
// get_leaf - standard version
data_node_type* get_leaf(
    T key, std::vector<TraversalNode>* traversal_path = nullptr) const {
  if (traversal_path) {
    traversal_path->push_back({superroot_, 0});
  }
  AlexNode<T, P>* cur = root_node_;

  while (!cur->is_leaf_) {
    auto node = static_cast<model_node_type*>(cur);
    int bucketID = node->model_.predict(key);
    bucketID =
        std::min<int>(std::max<int>(bucketID, 0), node->num_children_ - 1);
    if (traversal_path) {
      traversal_path->push_back({node, bucketID});
    }
    cur = node->children_[bucketID];
  }

  stats_.num_node_lookups += cur->level_;
  return static_cast<data_node_type*>(cur);
}
#endif

// create_superroot
void create_superroot() {
  if (!root_node_) return;
  delete_node(superroot_);
  superroot_ = new (model_node_allocator().allocate(1))
      model_node_type(static_cast<short>(root_node_->level_ - 1), allocator_);
  superroot_->num_children_ = 1;
  superroot_->children_ =
      new (pointer_allocator().allocate(1)) AlexNode<T, P>*[1];
  update_superroot_pointer();
}

// update_superroot_key_domain
void update_superroot_key_domain() {
  assert(stats_.num_inserts == 0 || root_node_->is_leaf_);
  istats_.key_domain_min_ = get_min_key();
  istats_.key_domain_max_ = get_max_key();
  istats_.num_keys_at_last_right_domain_resize = stats_.num_keys;
  istats_.num_keys_at_last_left_domain_resize = stats_.num_keys;
  istats_.num_keys_above_key_domain = 0;
  istats_.num_keys_below_key_domain = 0;
  superroot_->model_.a_ =
      1.0 / (istats_.key_domain_max_ - istats_.key_domain_min_);
  superroot_->model_.b_ =
      -1.0 * istats_.key_domain_min_ * superroot_->model_.a_;
}

// should_expand_right
bool should_expand_right() const {
  return (!root_node_->is_leaf_ &&
          ((istats_.num_keys_above_key_domain >= kMinOutOfDomainKeys &&
            istats_.num_keys_above_key_domain >=
                kOutOfDomainToleranceFactor *
                    (stats_.num_keys /
                         istats_.num_keys_at_last_right_domain_resize -
                     1)) ||
           istats_.num_keys_above_key_domain >= kMaxOutOfDomainKeys));
}

// should_expand_left
bool should_expand_left() const {
  return (!root_node_->is_leaf_ &&
          ((istats_.num_keys_below_key_domain >= kMinOutOfDomainKeys &&
            istats_.num_keys_below_key_domain >=
                kOutOfDomainToleranceFactor *
                    (stats_.num_keys /
                         istats_.num_keys_at_last_left_domain_resize -
                     1)) ||
           istats_.num_keys_below_key_domain >= kMaxOutOfDomainKeys));
}

// bulk_load_node
void bulk_load_node(const V values[], int num_keys, AlexNode<T, P>*& node,
                    int total_keys,
                    const LinearModel<T>* data_node_model = nullptr) {
  if (num_keys <= derived_params_.max_data_node_slots *
                      data_node_type::kInitDensity_ &&
      (node->cost_ < kNodeLookupsWeight || node->model_.a_ == 0)) {
    stats_.num_data_nodes++;
    auto data_node = new (data_node_allocator().allocate(1))
        data_node_type(node->level_, derived_params_.max_data_node_slots,
                       key_less_, allocator_);
    data_node->bulk_load(values, num_keys, data_node_model,
                         params_.approximate_model_computation);
    data_node->cost_ = node->cost_;
    delete_node(node);
    node = data_node;
    return;
  }

  std::vector<fanout_tree::FTNode> used_fanout_tree_nodes;
  std::pair<int, double> best_fanout_stats;
  if (experimental_params_.fanout_selection_method == 0) {
    int max_data_node_keys = static_cast<int>(
        derived_params_.max_data_node_slots * data_node_type::kInitDensity_);
    best_fanout_stats = fanout_tree::find_best_fanout_bottom_up<T, P>(
        values, num_keys, node, total_keys, used_fanout_tree_nodes,
        derived_params_.max_fanout, max_data_node_keys,
        params_.expected_insert_frac, params_.approximate_model_computation,
        params_.approximate_cost_computation, key_less_);
  } else if (experimental_params_.fanout_selection_method == 1) {
    best_fanout_stats = fanout_tree::find_best_fanout_top_down<T, P>(
        values, num_keys, node, total_keys, used_fanout_tree_nodes,
        derived_params_.max_fanout, params_.expected_insert_frac,
        params_.approximate_model_computation,
        params_.approximate_cost_computation, key_less_);
  }
  int best_fanout_tree_depth = best_fanout_stats.first;
  double best_fanout_tree_cost = best_fanout_stats.second;

  if (best_fanout_tree_cost < node->cost_ ||
      num_keys > derived_params_.max_data_node_slots *
                     data_node_type::kInitDensity_) {
    stats_.num_model_nodes++;
    auto model_node = new (model_node_allocator().allocate(1))
        model_node_type(node->level_, allocator_);
    if (best_fanout_tree_depth == 0) {
      best_fanout_tree_depth =
          static_cast<int>(std::log2(static_cast<double>(num_keys) /
                                     derived_params_.max_data_node_slots)) +
          1;
      used_fanout_tree_nodes.clear();
      int max_data_node_keys = static_cast<int>(
          derived_params_.max_data_node_slots * data_node_type::kInitDensity_);
      fanout_tree::compute_level<T, P>(
          values, num_keys, node, total_keys, used_fanout_tree_nodes,
          best_fanout_tree_depth, max_data_node_keys,
          params_.expected_insert_frac, params_.approximate_model_computation,
          params_.approximate_cost_computation);
    }
    int fanout = 1 << best_fanout_tree_depth;
    model_node->model_.a_ = node->model_.a_ * fanout;
    model_node->model_.b_ = node->model_.b_ * fanout;
    model_node->num_children_ = fanout;
    model_node->children_ =
        new (pointer_allocator().allocate(fanout)) AlexNode<T, P>*[fanout];

    int cur = 0;
    for (fanout_tree::FTNode& tree_node : used_fanout_tree_nodes) {
      auto child_node = new (model_node_allocator().allocate(1))
          model_node_type(static_cast<short>(node->level_ + 1), allocator_);
      child_node->cost_ = tree_node.cost;
      child_node->duplication_factor_ =
          static_cast<uint8_t>(best_fanout_tree_depth - tree_node.level);
      int repeats = 1 << child_node->duplication_factor_;
      double left_value = static_cast<double>(cur) / fanout;
      double right_value = static_cast<double>(cur + repeats) / fanout;
      double left_boundary = (left_value - node->model_.b_) / node->model_.a_;
      double right_boundary =
          (right_value - node->model_.b_) / node->model_.a_;
      child_node->model_.a_ = 1.0 / (right_boundary - left_boundary);
      child_node->model_.b_ = -child_node->model_.a_ * left_boundary;
      model_node->children_[cur] = child_node;
      LinearModel<T> child_data_node_model(tree_node.a, tree_node.b);
      bulk_load_node(values + tree_node.left_boundary,
                     tree_node.right_boundary - tree_node.left_boundary,
                     model_node->children_[cur], total_keys,
                     &child_data_node_model);
      model_node->children_[cur]->duplication_factor_ =
          static_cast<uint8_t>(best_fanout_tree_depth - tree_node.level);
      if (model_node->children_[cur]->is_leaf_) {
        static_cast<data_node_type*>(model_node->children_[cur])
            ->expected_avg_exp_search_iterations_ =
            tree_node.expected_avg_search_iterations;
        static_cast<data_node_type*>(model_node->children_[cur])
            ->expected_avg_shifts_ = tree_node.expected_avg_shifts;
      }
      for (int i = cur + 1; i < cur + repeats; i++) {
        model_node->children_[i] = model_node->children_[cur];
      }
      cur += repeats;
    }

    delete_node(node);
    node = model_node;
  } else {
    stats_.num_data_nodes++;
    auto data_node = new (data_node_allocator().allocate(1))
        data_node_type(node->level_, derived_params_.max_data_node_slots,
                       key_less_, allocator_);
    data_node->bulk_load(values, num_keys, data_node_model,
                         params_.approximate_model_computation);
    data_node->cost_ = node->cost_;
    delete_node(node);
    node = data_node;
  }
}

// merge
void merge(data_node_type* leaf, T key) {
  std::vector<TraversalNode> traversal_path;
  auto leaf_dup = get_leaf(key, &traversal_path);
  if (leaf_dup != leaf) {
    if (leaf_dup->prev_leaf_ == leaf) {
      correct_traversal_path(leaf, traversal_path, true);
    } else if (leaf_dup->next_leaf_ == leaf) {
      correct_traversal_path(leaf, traversal_path, false);
    } else {
      assert(false);
      return;
    }
  }
  if (traversal_path.size() == 1) {
    return;
  }
  int path_pos = static_cast<int>(traversal_path.size()) - 1;
  TraversalNode tn = traversal_path[path_pos];
  model_node_type* parent = tn.node;
  int bucketID = tn.bucketID;
  int repeats = 1 << leaf->duplication_factor_;

  while (path_pos >= 0) {
    while (leaf->num_keys_ == 0 && repeats < parent->num_children_) {
      int start_bucketID = bucketID - (bucketID % repeats);
      int end_bucketID = start_bucketID + repeats;
      bool adjacent_to_right =
          (bucketID % (repeats << 1) == bucketID % repeats);
      data_node_type* adjacent_leaf = nullptr;

      if (adjacent_to_right && parent->children_[end_bucketID]->is_leaf_) {
        adjacent_leaf =
            static_cast<data_node_type*>(parent->children_[end_bucketID]);
      } else if (!adjacent_to_right &&
                 parent->children_[start_bucketID - 1]->is_leaf_) {
        adjacent_leaf = static_cast<data_node_type*>(
            parent->children_[start_bucketID - 1]);
      } else {
        break;
      }

      if (leaf->duplication_factor_ != adjacent_leaf->duplication_factor_) {
        break;
      }

      for (int i = start_bucketID; i < end_bucketID; i++) {
        parent->children_[i] = adjacent_leaf;
      }
      if (adjacent_to_right) {
        adjacent_leaf->prev_leaf_ = leaf->prev_leaf_;
        if (leaf->prev_leaf_) {
          leaf->prev_leaf_->next_leaf_ = adjacent_leaf;
        }
      } else {
        adjacent_leaf->next_leaf_ = leaf->next_leaf_;
        if (leaf->next_leaf_) {
          leaf->next_leaf_->prev_leaf_ = adjacent_leaf;
        }
      }
      adjacent_leaf->duplication_factor_++;
      delete_node(leaf);
      stats_.num_data_nodes--;
      leaf = adjacent_leaf;
      repeats = 1 << leaf->duplication_factor_;
    }

    if (repeats == parent->num_children_) {
      leaf->duplication_factor_ = parent->duplication_factor_;
      repeats = 1 << leaf->duplication_factor_;
      bool is_root_node = (parent == root_node_);
      delete_node(parent);
      stats_.num_model_nodes--;

      if (is_root_node) {
        root_node_ = leaf;
        update_superroot_pointer();
        break;
      }

      path_pos--;
      tn = traversal_path[path_pos];
      parent = tn.node;
      bucketID = tn.bucketID;
      int start_bucketID = bucketID - (bucketID % repeats);
      int end_bucketID = start_bucketID + repeats;
      for (int i = start_bucketID; i < end_bucketID; i++) {
        parent->children_[i] = leaf;
      }
    } else {
      break;
    }
  }
}
```

---

### Code Snippet 4

```cpp
// expand_root method
void expand_root(T key, bool expand_left) {
    auto root = static_cast<model_node_type*>(root_node_);

    T domain_size = istats_.key_domain_max_ - istats_.key_domain_min_;
    int expansion_factor;
    T new_domain_min = istats_.key_domain_min_;
    T new_domain_max = istats_.key_domain_max_;
    data_node_type* outermost_node;
    if (expand_left) {
      if constexpr (std::is_integral<T>::value){
        T key_difference = istats_.key_domain_min_ - std::min(key, get_min_key());
        expansion_factor = pow_2_round_up((key_difference + domain_size - 1) / domain_size + 1);
      }
      else{
        auto key_difference = static_cast<double>(istats_.key_domain_min_ -
                                                std::min(key, get_min_key()));
        expansion_factor = pow_2_round_up(static_cast<int>(
            std::ceil((key_difference + domain_size) / domain_size)));
      }
      T half_expandable_domain =
          istats_.key_domain_max_ / 2 - std::numeric_limits<T>::lowest() / 2;
      T half_expanded_domain_size = expansion_factor / 2 * domain_size;
      if (half_expandable_domain < half_expanded_domain_size) {
        new_domain_min = std::numeric_limits<T>::lowest();
      } else {
        new_domain_min = istats_.key_domain_max_;
        new_domain_min -= half_expanded_domain_size;
        new_domain_min -= half_expanded_domain_size;
      }
      istats_.num_keys_at_last_left_domain_resize = stats_.num_keys;
      istats_.num_keys_below_key_domain = 0;
      outermost_node = first_data_node();
    } else {
      if constexpr (std::is_integral<T>::value){
        T key_difference = std::max(key, get_max_key()) - istats_.key_domain_max_;
        expansion_factor = pow_2_round_up((key_difference + domain_size - 1) / domain_size + 1);
      }
      else{
        auto key_difference = static_cast<double>(std::max(key, get_max_key()) -
                                                istats_.key_domain_max_);
        expansion_factor = pow_2_round_up(static_cast<int>(
            std::ceil((key_difference + domain_size) / domain_size)));
      }
      T half_expandable_domain =
          std::numeric_limits<T>::max() / 2 - istats_.key_domain_min_ / 2;
      T half_expanded_domain_size = expansion_factor / 2 * domain_size;
      if (half_expandable_domain < half_expanded_domain_size) {
        new_domain_max = std::numeric_limits<T>::max();
      } else {
        new_domain_max = istats_.key_domain_min_;
        new_domain_max += half_expanded_domain_size;
        new_domain_max += half_expanded_domain_size;
      }
      istats_.num_keys_at_last_right_domain_resize = stats_.num_keys;
      istats_.num_keys_above_key_domain = 0;
      outermost_node = last_data_node();
    }
    assert(expansion_factor > 1);

    int new_nodes_start;
    int new_nodes_end;
    if (static_cast<size_t>(root->num_children_) * expansion_factor <=
        static_cast<size_t>(derived_params_.max_fanout)) {
      stats_.num_model_node_expansions++;
      stats_.num_model_node_expansion_pointers += root->num_children_;

      int new_num_children = root->num_children_ * expansion_factor;
      auto new_children = new (pointer_allocator().allocate(new_num_children))
          AlexNode<T, P>*[new_num_children];
      int copy_start;
      if (expand_left) {
        copy_start = new_num_children - root->num_children_;
        new_nodes_start = 0;
        new_nodes_end = copy_start;
        root->model_.b_ += new_num_children - root->num_children_;
      } else {
        copy_start = 0;
        new_nodes_start = root->num_children_;
        new_nodes_end = new_num_children;
      }
      for (int i = 0; i < root->num_children_; i++) {
        new_children[copy_start + i] = root->children_[i];
      }
      pointer_allocator().deallocate(root->children_, root->num_children_);
      root->children_ = new_children;
      root->num_children_ = new_num_children;
    } else {
      auto new_root = new (model_node_allocator().allocate(1))
          model_node_type(static_cast<short>(root->level_ - 1), allocator_);
      new_root->model_.a_ = root->model_.a_ / root->num_children_;
      new_root->model_.b_ = root->model_.b_ / root->num_children_;
      if (expand_left) {
        new_root->model_.b_ += expansion_factor - 1;
      }
      new_root->num_children_ = expansion_factor;
      new_root->children_ = new (pointer_allocator().allocate(expansion_factor))
          AlexNode<T, P>*[expansion_factor];
      if (expand_left) {
        new_root->children_[expansion_factor - 1] = root;
        new_nodes_start = 0;
      } else {
        new_root->children_[0] = root;
        new_nodes_start = 1;
      }
      new_nodes_end = new_nodes_start + expansion_factor - 1;
      root_node_ = new_root;
      update_superroot_pointer();
      root = new_root;
    }
    int in_bounds_new_nodes_start = new_nodes_start;
    int in_bounds_new_nodes_end = new_nodes_end;
    if (expand_left) {
      in_bounds_new_nodes_start =
          std::max(new_nodes_start, root->model_.predict(new_domain_min));
    } else {
      in_bounds_new_nodes_end =
          std::min(new_nodes_end, root->model_.predict(new_domain_max) + 1);
    }

    int n = root->num_children_ - (new_nodes_end - new_nodes_start);
    assert(root->num_children_ % n == 0);
    auto new_node_duplication_factor =
        static_cast<uint8_t>(log_2_round_down(n));
    if (expand_left) {
      T left_boundary_value = istats_.key_domain_min_;
      int left_boundary = outermost_node->lower_bound(left_boundary_value);
      data_node_type* next = outermost_node;
      for (int i = new_nodes_end; i > new_nodes_start; i -= n) {
        int right_boundary = left_boundary;
        if (i - n <= in_bounds_new_nodes_start) {
          left_boundary = 0;
        } else {
          left_boundary_value -= domain_size;
          left_boundary = outermost_node->lower_bound(left_boundary_value);
        }
        data_node_type* new_node = bulk_load_leaf_node_from_existing(
            outermost_node, left_boundary, right_boundary, true);
        new_node->level_ = static_cast<short>(root->level_ + 1);
        new_node->duplication_factor_ = new_node_duplication_factor;
        if (next) {
          next->prev_leaf_ = new_node;
        }
        new_node->next_leaf_ = next;
        next = new_node;
        for (int j = i - 1; j >= i - n; j--) {
          root->children_[j] = new_node;
        }
      }
    } else {
      T right_boundary_value = istats_.key_domain_max_;
      int right_boundary = outermost_node->lower_bound(right_boundary_value);
      data_node_type* prev = nullptr;
      for (int i = new_nodes_start; i < new_nodes_end; i += n) {
        int left_boundary = right_boundary;
        if (i + n >= in_bounds_new_nodes_end) {
          right_boundary = outermost_node->data_capacity_;
        } else {
          right_boundary_value += domain_size;
          right_boundary = outermost_node->lower_bound(right_boundary_value);
        }
        data_node_type* new_node = bulk_load_leaf_node_from_existing(
            outermost_node, left_boundary, right_boundary, true);
        new_node->level_ = static_cast<short>(root->level_ + 1);
        new_node->duplication_factor_ = new_node_duplication_factor;
        if (prev) {
          prev->next_leaf_ = new_node;
        }
        new_node->prev_leaf_ = prev;
        prev = new_node;
        for (int j = i; j < i + n; j++) {
          root->children_[j] = new_node;
        }
      }
    }

    if (expand_left) {
      outermost_node->erase_range(new_domain_min, istats_.key_domain_min_);
      auto last_new_leaf =
          static_cast<data_node_type*>(root->children_[new_nodes_end - 1]);
      outermost_node->prev_leaf_ = last_new_leaf;
      last_new_leaf->next_leaf_ = outermost_node;
    } else {
      outermost_node->erase_range(istats_.key_domain_max_, new_domain_max,
                                  true);
      auto first_new_leaf =
          static_cast<data_node_type*>(root->children_[new_nodes_start]);
      outermost_node->next_leaf_ = first_new_leaf;
      first_new_leaf->prev_leaf_ = outermost_node;
    }

    istats_.key_domain_min_ = new_domain_min;
    istats_.key_domain_max_ = new_domain_max;
  }

// best_split_propagation method
int best_split_propagation(const std::vector<TraversalNode>& traversal_path,
                           bool verbose = false) const {
    if (root_node_->is_leaf_) {
      return superroot_->level_;
    }

    std::vector<SplitDecisionCosts> traversal_costs;
    for (const TraversalNode& tn : traversal_path) {
      double stop_cost;
      AlexNode<T, P>* next = tn.node->children_[tn.bucketID];
      if (next->duplication_factor_ > 0) {
        stop_cost = 0;
      } else {
        stop_cost =
            tn.node->num_children_ >= derived_params_.max_fanout
                ? std::numeric_limits<double>::max()
                : tn.node->num_children_ + SplitDecisionCosts::base_cost;
      }
      traversal_costs.push_back(
          {stop_cost,
           tn.node->num_children_ <= 2
               ? 0
               : tn.node->num_children_ / 2 + SplitDecisionCosts::base_cost});
    }

    double cumulative_cost = 0;
    double best_cost = std::numeric_limits<double>::max();
    int best_path_level = superroot_->level_;
    for (int i = traversal_costs.size() - 1; i >= 0; i--) {
      SplitDecisionCosts& c = traversal_costs[i];
      if (c.stop_cost != std::numeric_limits<double>::max() &&
          cumulative_cost + c.stop_cost < best_cost) {
        best_cost = cumulative_cost + c.stop_cost;
        best_path_level = traversal_path[i].node->level_;
      }
      cumulative_cost += c.split_cost;
    }

    if (verbose) {
      std::cout << "[Best split propagation] best level: " << best_path_level
                << ", parent level: " << traversal_path.back().node->level_
                << ", best cost: " << best_cost
                << ", traversal path (level/addr/n_children): ";
      for (const TraversalNode& tn : traversal_path) {
        std::cout << tn.node->level_ << "/" << tn.node << "/"
                  << tn.node->num_children_ << " ";
      }
      std::cout << std::endl;
    }
    return best_path_level;
  }
```

---

### Code Snippet 5

Please provide your full detailed technical analysis of the PGM-Index codebase that you gathered. I need all the details about their piecewise linear model algorithm, the shrinking cone technique, segment computation, recursive index structure, dynamic variant, and how it all compares to simple per-node OLS.

---

## Full Technical Analysis Reports

### Comprehensive ALEX Learned Index Analysis {#alex-full-analysis}



## Comprehensive Technical Analysis of the ALEX Learned Index

Based on a thorough reading of the actual ALEX source code from https://github.com/microsoft/ALEX across the four core files: `alex_base.h`, `alex_nodes.h`, `alex.h`, and `alex_fanout_tree.h`.

---

### 1. Architecture Overview

ALEX is a header-only C++14 library. The six files in `src/core/` are:

| File | Size | Role |
|---|---|---|
| `alex_base.h` | ~11 KB | LinearModel, LinearModelBuilder, bitmap helpers, cost model weights, stat accumulators |
| `alex_nodes.h` | ~83 KB | AlexModelNode (internal nodes) and AlexDataNode (leaf nodes) |
| `alex.h` | ~116 KB | Top-level Alex class: tree traversal, bulk load, insert, split, merge, domain expansion |
| `alex_fanout_tree.h` | ~19 KB | Fanout tree optimizer for finding best split configurations |
| `alex_map.h` | ~8 KB | std::map-compatible wrapper |
| `alex_multimap.h` | ~7 KB | std::multimap-compatible wrapper |

The tree structure is a Recursive Model Index (RMI) with two node types:
- **AlexModelNode**: Internal nodes with a linear model and an array of child pointers. Analogous to B+ tree internal nodes.
- **AlexDataNode**: Leaf nodes with a linear model and a gapped array of key-value pairs. Analogous to B+ tree leaf nodes.

Both node types inherit from `AlexNode<T, P>` which holds the shared `LinearModel<T> model_`, `cost_`, `level_`, `is_leaf_`, and `duplication_factor_` fields.

---

### 2. Linear Models: Training, Prediction, and Error Tracking

#### 2.1 Model Representation (from `alex_base.h`)

The model is minimal -- just two doubles representing a line:

```cpp
template <class T>
class LinearModel {
 public:
  double a_ = 0;  // slope
  double b_ = 0;  // intercept

  inline int predict(T key) const {
    return static_cast<int>(a_ * static_cast<double>(key) + b_);
  }

  inline double predict_double(T key) const {
    return a_ * static_cast<double>(key) + b_;
  }

  void expand(double expansion_factor) {
    a_ *= expansion_factor;
    b_ *= expansion_factor;
  }
};
```

Every node in the tree -- model nodes and data nodes alike -- stores one `LinearModel<T>`. Model nodes use it to route keys to children. Data nodes use it to predict positions within the gapped array. The `predict()` method truncates to `int`; the `predict_double()` variant is used when higher precision is needed (e.g., boundary detection in the safe-lookup mode).

#### 2.2 Model Training via OLS (from `alex_base.h`)

`LinearModelBuilder<T>` accumulates statistics in a single pass and then solves the ordinary least squares regression:

```cpp
class LinearModelBuilder {
  int count_ = 0;
  long double x_sum_ = 0;   // sum of keys
  long double y_sum_ = 0;   // sum of positions
  long double xx_sum_ = 0;  // sum of key^2
  long double xy_sum_ = 0;  // sum of key*position
  T x_min_, x_max_;
  double y_min_, y_max_;

  void add(T x, int y) {
    count_++;
    x_sum_ += static_cast<long double>(x);
    y_sum_ += static_cast<long double>(y);
    xx_sum_ += static_cast<long double>(x) * x;
    xy_sum_ += static_cast<long double>(x) * y;
    x_min_ = std::min<T>(x, x_min_);
    x_max_ = std::max<T>(x, x_max_);
    y_min_ = std::min<double>(y, y_min_);
    y_max_ = std::max<double>(y, y_max_);
  }

  void build() {
    // Standard OLS formula
    auto slope = (count_ * xy_sum_ - x_sum_ * y_sum_) /
                 (count_ * xx_sum_ - x_sum_ * x_sum_);
    auto intercept = (y_sum_ - slope * x_sum_) / count_;

    // Fallback: if slope <= 0 due to floating point errors, fit a spline
    if (model_->a_ <= 0) {
      model_->a_ = (y_max_ - y_min_) / (x_max_ - x_min_);
      model_->b_ = -static_cast<double>(x_min_) * model_->a_;
    }
  }
};
```

Key design decisions:
- **`long double` accumulators**: Prevents catastrophic cancellation when key values are large (e.g., uint64 timestamps in the hundreds of millions).
- **Min/max tracking**: Provides a safety net. If OLS gives a non-positive slope (which would break the monotonicity assumption for sorted data), the builder falls back to a simple two-point spline through (x_min, y_min) and (x_max, y_max).
- **Degenerate cases**: If `count_ <= 1`, slope is set to 0 and intercept to y_sum. If all keys are identical (zero denominator), slope is 0 and intercept is the average position.

#### 2.3 Sampling-Based Model Training (from `alex_nodes.h`)

For large data nodes, ALEX avoids scanning every key:

```cpp
static void build_model_sampling(const V* values, int num_keys,
                                 LinearModel<T>* model) {
  // Start with a coarse sample, progressively refine
  int step_size = ...; // computed to give ~10 initial samples
  
  while (step_size > 1) {
    step_size /= sample_size_multiplier;  // multiplier = 2
    // Add intermediate samples to the builder
    builder.build();

    // Check convergence: if relative change in slope < 1% and
    // relative change in intercept < 1% (or absolute change < 0.5),
    // stop early
    if (rel_change_in_a < 0.01 &&
        (rel_change_in_b < 0.01 || abs_change_in_b < 0.5)) {
      return;
    }
  }
}
```

The convergence check means that for well-behaved distributions, the model can be trained from a small fraction of the data.

#### 2.4 Model Expansion

When a model is trained on positions [0, num_keys), it must be rescaled to map into a gapped array of `data_capacity` slots. This is accomplished by the `expand()` method:

```cpp
void expand(double expansion_factor) {
    a_ *= expansion_factor;
    b_ *= expansion_factor;
}
```

The typical expansion factor is `data_capacity / num_keys`. For example, if a model was trained to map 1000 keys into [0, 1000) and the gapped array has capacity 1429 (at 70% density), the model is scaled by 1.429 so predictions map into [0, 1429).

---

### 3. Gapped Arrays: Layout, Density Control, Expansion, Contraction

#### 3.1 Data Node Physical Layout

Each `AlexDataNode` stores:
- **Separate key and payload arrays** (default, controlled by `ALEX_DATA_NODE_SEP_ARRAYS`):
  ```cpp
  T* key_slots_ = nullptr;       // keys array
  P* payload_slots_ = nullptr;   // payloads array
  ```
  Separating them improves cache efficiency for key-only scans (lookups only touch the key array until the final payload fetch).

- **Bitmap** tracking occupied positions:
  ```cpp
  uint64_t* bitmap_ = nullptr;
  int bitmap_size_ = 0;  // number of 64-bit words
  ```
  One bit per slot. A set bit means the position holds a real key; an unset bit means it is a gap.

- **Gap-fill invariant**: Gap positions are filled with the key of the next real entry to the right, or `kEndSentinel_ = std::numeric_limits<T>::max()` for trailing gaps. This is critical -- it means the key array is sorted even through gaps, enabling binary and exponential search to work without gap-awareness.

#### 3.2 Bitmap Operations (from `alex_nodes.h`)

```cpp
inline bool check_exists(int pos) const {
  int bitmap_pos = pos >> 6;          // which 64-bit word
  int bit_pos = pos - (bitmap_pos << 6);  // which bit within the word
  return static_cast<bool>(bitmap_[bitmap_pos] & (1ULL << bit_pos));
}

inline void set_bit(int pos) {
  int bitmap_pos = pos >> 6;
  int bit_pos = pos - (bitmap_pos << 6);
  bitmap_[bitmap_pos] |= (1ULL << bit_pos);
}

inline void unset_bit(int pos) {
  int bitmap_pos = pos >> 6;
  int bit_pos = pos - (bitmap_pos << 6);
  bitmap_[bitmap_pos] &= ~(1ULL << bit_pos);
}
```

Helper functions from `alex_base.h` for bitmap manipulation:
```cpp
inline uint64_t extract_rightmost_one(uint64_t value) {
  return value & -static_cast<int64_t>(value);
}
inline uint64_t remove_rightmost_one(uint64_t value) {
  return value & (value - 1);
}
inline int count_ones(uint64_t value) {
  return static_cast<int>(_mm_popcnt_u64(value));
}
```

#### 3.3 Density Constants

```cpp
static constexpr double kMaxDensity_ = 0.8;   // triggers expansion
static constexpr double kInitDensity_ = 0.7;   // initial load factor during bulk load
static constexpr double kMinDensity_ = 0.6;    // triggers contraction; also target after expansion
```

The capacity is always computed as:
```cpp
data_capacity_ = std::max(static_cast<int>(num_keys / density), num_keys + 1);
```

Dynamic thresholds:
```cpp
expansion_threshold_ = min(max(data_capacity_ * kMaxDensity_, num_keys + 1), data_capacity_);
contraction_threshold_ = data_capacity_ * kMinDensity_;
```

#### 3.4 Bulk Loading (from `alex_nodes.h`)

During bulk load, keys are placed at their model-predicted positions with a forward sweep:

```cpp
void bulk_load(const V values[], int num_keys, ...) {
  initialize(num_keys, kInitDensity_);  // allocate arrays at 70% density
  build_model(values, num_keys, &(this->model_), ...);
  this->model_.expand(static_cast<double>(data_capacity_) / num_keys);

  int last_position = -1;
  for (int i = 0; i < num_keys; i++) {
    int position = this->model_.predict(values[i].first);
    position = std::max<int>(position, last_position + 1);  // no collisions
    
    // If running out of room, pack remaining keys contiguously
    int positions_remaining = data_capacity_ - position;
    if (positions_remaining < keys_remaining) {
      // fill the rest contiguously starting at data_capacity_ - keys_remaining
      break;
    }

    // Fill gaps with the current key (gap-fill invariant)
    for (int j = last_position + 1; j < position; j++) {
      key_slots_[j] = values[i].first;
    }
    key_slots_[position] = values[i].first;
    payload_slots_[position] = values[i].second;
    set_bit(position);
    last_position = position;
  }

  // Fill trailing gaps with sentinel
  for (int i = last_position + 1; i < data_capacity_; i++) {
    key_slots_[i] = kEndSentinel_;
  }
}
```

The `std::max<int>(position, last_position + 1)` is essential -- it prevents two keys from being placed at the same position, creating a greedy left-to-right placement that preserves order. If the model runs out of room near the end, the remaining keys are packed contiguously.

#### 3.5 Expansion on Insert (from `alex_nodes.h`)

The insert method checks capacity before proceeding:

```cpp
std::pair<int, int> insert(const T& key, const P& payload) {
  // Periodic catastrophic check every 64 inserts
  if (num_inserts_ % 64 == 0 && catastrophic_cost()) {
    return {2, -1};  // signal caller: force split
  }

  if (num_keys_ >= expansion_threshold_) {
    if (significant_cost_deviation()) return {1, -1};  // signal: split
    if (catastrophic_cost())          return {2, -1};  // signal: force split
    if (num_keys_ > max_slots_ * kMinDensity_) return {3, -1}; // too big
    
    // Otherwise: resize in place
    bool keep_left = is_append_mostly_right();
    bool keep_right = is_append_mostly_left();
    resize(kMinDensity_, false, keep_left, keep_right);
    num_resizes_++;
  }
  // proceed with actual insert...
}
```

The fail codes (1, 2, 3) are returned to the top-level `Alex::insert()` which handles structural changes (splits). This separation of concerns keeps the data node logic focused on local operations.

#### 3.6 The `resize()` Method (from `alex_nodes.h`)

This is the workhorse for both expansion and contraction:

```cpp
void resize(double target_density, bool force_retrain = false,
            bool keep_left = false, bool keep_right = false) {
  int new_data_capacity = max(num_keys_ / target_density, num_keys_ + 1);
  // Allocate new arrays and bitmap

  if (num_keys_ < 50 || force_retrain) {
    // Full retrain: rebuild model from scratch
    const_iterator_type it(this, 0);
    LinearModelBuilder<T> builder(&(this->model_));
    for (int i = 0; ...; it++, i++) {
      builder.add(it.key(), i);
    }
    builder.build();
    this->model_.expand(new_data_capacity / num_keys_);
  } else {
    // Lazy: just rescale the existing model
    if (keep_right) {
      this->model_.b_ += (new_data_capacity - data_capacity_);
    } else if (!keep_left) {
      this->model_.expand(new_data_capacity / data_capacity_);
    }
  }

  // Re-place all keys using model-based bulk load into new arrays
  // (same forward sweep as bulk_load)
  // Swap in new arrays, deallocate old ones
}
```

This is a key insight into ALEX's lazy retraining strategy: for nodes with 50+ keys, resize merely rescales the model proportionally rather than retraining from scratch.

#### 3.7 Contraction on Delete

When deletions bring the key count below the contraction threshold:
```cpp
void erase_one_at(int pos) {
  // ... remove the key, fix gap-fill invariant ...
  num_keys_--;
  if (num_keys_ < contraction_threshold_) {
    resize(kMaxDensity_);  // contract to 80% density
    num_resizes_++;
  }
}
```

Contraction uses `kMaxDensity_` as the target, bringing the node to a tighter packing that frees memory.

#### 3.8 Append-Mostly Optimization

ALEX detects directional insert patterns:

```cpp
int num_right_out_of_bounds_inserts_ = 0;
int num_left_out_of_bounds_inserts_ = 0;
static constexpr double kAppendMostlyThreshold = 0.9;

inline bool is_append_mostly_right() const {
  return static_cast<double>(num_right_out_of_bounds_inserts_) /
             num_inserts_ > kAppendMostlyThreshold;
}
```

When 90%+ of inserts exceed the current `max_key_`, the node is "append-mostly right." During resize, the `keep_left` flag causes the model to NOT be rescaled symmetrically -- instead, the left portion is packed tightly while gaps are concentrated on the right where inserts are arriving. The analogous `keep_right` flag handles left-appending patterns.

---

### 4. Exponential Search for Model Error Correction

#### 4.1 The Algorithm (from `alex_nodes.h`)

After predicting position `m`, ALEX corrects using exponential search:

```cpp
template <class K>
inline int exponential_search_upper_bound(int m, const K& key) {
  int bound = 1;
  int l, r;  // binary search bounds
  
  if (key_greater(ALEX_DATA_NODE_KEY_AT(m), key)) {
    // Prediction was too high -- search left
    int size = m;
    while (bound < size && key_greater(ALEX_DATA_NODE_KEY_AT(m - bound), key)) {
      bound *= 2;
      num_exp_search_iterations_++;
    }
    l = m - std::min<int>(bound, size);
    r = m - bound / 2;
  } else {
    // Prediction was too low or exact -- search right
    int size = data_capacity_ - m;
    while (bound < size && key_lessequal(ALEX_DATA_NODE_KEY_AT(m + bound), key)) {
      bound *= 2;
      num_exp_search_iterations_++;
    }
    l = m + bound / 2;
    r = m + std::min<int>(bound, size);
  }
  return binary_search_upper_bound(l, r, key);
}
```

The lower-bound variant (`exponential_search_lower_bound`) is analogous but uses `key_greaterequal` and `key_less` comparisons.

#### 4.2 Complexity Analysis

If the model prediction error is `e = |predicted - actual|`:
- The while loop doubles `bound` from 1 to 2 to 4 ... until it overshoots, taking `O(log e)` iterations.
- The final binary search on the narrowed range `[bound/2, bound]` also takes `O(log e)` comparisons.
- Total: `O(log e)` comparisons.

If the model is perfect (e = 0), the first comparison resolves it: just 1 key access.

#### 4.3 Why Exponential Search Over Other Approaches

This is a deliberate design choice over alternatives:
- **Linear scan** from prediction: O(e), which is terrible if the model degrades.
- **Binary search** over the full array: O(log n), which ignores model accuracy entirely.
- **Exponential search** from prediction: O(log e), which adapts to actual model quality. For a good model (small e), it is nearly O(1). For a bad model, it gracefully degrades.

#### 4.4 Interaction with Gap-Filled Arrays

Because gaps are filled with the key of the next real entry, the key array is monotonically non-decreasing everywhere. This means exponential search and binary search work correctly without needing to skip gaps. The bitmap is only consulted after search completes, to check whether the found position is a real key (`check_exists`) or to advance to the next real position (`get_next_filled_position`).

#### 4.5 Usage in Lookups

```cpp
int find_key(const T& key) {
  num_lookups_++;
  int predicted_pos = predict_position(key);  // model_.predict clamped to [0, capacity-1]
  int pos = exponential_search_upper_bound(predicted_pos, key) - 1;
  if (pos < 0 || !key_equal(ALEX_DATA_NODE_KEY_AT(pos), key)) {
    return -1;
  }
  return pos;
}
```

For inserts, the `find_insert_position` method finds the correct slot:
```cpp
std::pair<int, int> find_insert_position(const T& key) {
  int predicted_pos = predict_position(key);
  int pos = exponential_search_upper_bound(predicted_pos, key);
  if (predicted_pos <= pos || check_exists(pos)) {
    return {pos, pos};
  } else {
    // Predicted position is between the key's actual upper bound and an existing key
    // Use the predicted position (closer to where the model says it should go)
    return {std::min(predicted_pos, get_next_filled_position(pos, true) - 1), pos};
  }
}
```

This is subtle -- when inserting into a gap region, ALEX prefers the model-predicted position over the searched position, because placing the key where the model expects it maintains model accuracy.

---

### 5. Cost Model and Splitting Decisions

#### 5.1 Cost Model Weights (from `alex_base.h`)

```cpp
// Intra-node (data node) cost weights
constexpr double kExpSearchIterationsWeight = 20;  // ~cost of one exp search step
constexpr double kShiftsWeight = 0.5;              // ~cost of one element shift

// Inter-node (tree traversal) cost weights
constexpr double kNodeLookupsWeight = 20;          // ~cost of one tree level traversal
constexpr double kModelSizeWeight = 5e-7;          // memory cost per byte
```

These weights are calibrated so that one exponential search iteration costs about the same as one tree-level traversal (both involve a cache miss and comparison), while element shifts are much cheaper (sequential memory access).

#### 5.2 Expected Cost Formula

The total expected cost of operations on a data node is:

```
cost = kExpSearchIterationsWeight * E[search_iterations]
     + kShiftsWeight * E[shifts_per_insert] * insert_fraction
```

Where:
- `E[search_iterations]` = mean of `log2(|predicted - actual| + 1)` across all keys.
- `E[shifts_per_insert]` = expected number of element shifts per insert, derived from the density pattern.

#### 5.3 Stat Accumulators (from `alex_base.h`)

The expected search iterations accumulator:
```cpp
class ExpectedSearchIterationsAccumulator : public StatAccumulator {
  void accumulate(int actual_position, int predicted_position) override {
    cumulative_log_error_ +=
        std::log2(std::abs(predicted_position - actual_position) + 1);
    count_++;
  }
  double get_stat() override {
    return cumulative_log_error_ / count_;
  }
};
```

The expected shifts accumulator is more sophisticated. It tracks "dense regions" -- contiguous runs of keys with no gaps:
```cpp
class ExpectedShiftsAccumulator : public StatAccumulator {
  void accumulate(int actual_position, int) override {
    if (actual_position > last_position_ + 1) {
      // End of a dense region
      long long dense_region_length = last_position_ - dense_region_start_idx_ + 1;
      num_expected_shifts_ += (dense_region_length * dense_region_length) / 4;
      dense_region_start_idx_ = actual_position;
    }
    last_position_ = actual_position;
  }
};
```

The formula `n^2/4` comes from the fact that inserting uniformly at random into a contiguous region of `n` keys requires, on average, shifting `(n-1)/2` keys, and the total expected shifts across all possible insert points is approximately `n^2/4`.

#### 5.4 Computing Expected Cost Without Materializing the Array (from `alex_nodes.h`)

`compute_expected_cost` uses `build_node_implicit` to simulate the bulk-load placement without allocating memory:

```cpp
static void build_node_implicit(const V* values, int num_keys,
                                int data_capacity, StatAccumulator* acc,
                                const LinearModel<T>* model) {
  int last_position = -1;
  int keys_remaining = num_keys;
  for (int i = 0; i < num_keys; i++) {
    int predicted_position = clamp(model->predict(values[i].first), 0, data_capacity - 1);
    int actual_position = max(predicted_position, last_position + 1);
    // Handle overflow: if not enough room, pack remaining keys contiguously
    acc->accumulate(actual_position, predicted_position);
    last_position = actual_position;
    keys_remaining--;
  }
}
```

This mirrors the exact logic of `bulk_load()` but only accumulates statistics. It is used extensively during fanout tree evaluation to compare costs of different split configurations.

#### 5.5 Sampling-Based Cost Computation

For very large nodes, even the implicit build is expensive. `compute_expected_cost_sampling` uses progressive sampling with convergence detection:

```cpp
// Take samples of increasing size
// For each sample, compute cost on a proportionally smaller implicit array
// Check if 3 consecutive samples show a predictable trend (linear extrapolation)
// If yes, extrapolate to full size and return
```

The search iterations extrapolate linearly in log-space (log2 of sample size vs. iterations). The shifts extrapolate in log-log space (log2 of sample size vs. log2 of shifts), because shift counts grow polynomially with size.

---

### 6. Fanout Tree Optimization (from `alex_fanout_tree.h`)

#### 6.1 Purpose

When ALEX needs to split a data node, it must decide: split into how many children, and where to place the boundaries? The fanout tree finds the optimal answer.

#### 6.2 FTNode Structure

```cpp
struct FTNode {
  int level;          // level in the fanout tree
  int node_id;        // position within level
  double cost;        // expected cost for this partition
  int left_boundary;  // start index in source data
  int right_boundary; // end index (exclusive) in source data
  bool use;           // whether this node is selected
  double expected_avg_search_iterations;
  double expected_avg_shifts;
  double a, b;        // pre-computed model parameters
  int num_keys;
};
```

#### 6.3 Bottom-Up Algorithm (`find_best_fanout_bottom_up`)

This is the primary method used during both bulk loading and runtime splits:

1. **Evaluate complete levels**: For fanout 2, 4, 8, 16, ..., up to `max_fanout`:
   - Partition the keys using the parent model (the model predicts which bucket each key belongs to).
   - For each bucket, build a local model and compute expected cost via `compute_expected_cost`.
   - The total cost at each fanout includes a traversal penalty: `kNodeLookupsWeight + kModelSizeWeight * fanout * (sizeof(DataNode) + sizeof(pointer)) * total_keys / num_keys`.

2. **Early stopping**: If costs increase for two consecutive fanout levels, stop. The reasoning is that cost typically follows a U-shape -- decreasing as fanout increases (smaller nodes, better models) then increasing (traversal overhead dominates).

3. **Select best level**: Choose the fanout with minimum total cost.

4. **Merge upward** (`merge_nodes_upwards`): After selecting the best level, check pairs of sibling nodes. If merging two siblings (using the parent-level model for the combined region) reduces cost, merge them:
   ```cpp
   double merging_cost_saving =
       (left_cost * num_left_keys / num_node_keys) +
       (right_cost * num_right_keys / num_node_keys) -
       parent_cost +
       (kModelSizeWeight * sizeof(DataNode) * total_keys / num_node_keys);
   if (merging_cost_saving >= 0) {
       // Merge: mark children as unused, mark parent as used
   }
   ```
   The savings include recouping the memory cost of one eliminated data node. This bottom-up merge creates non-uniform fanout -- some subtrees can have coarser granularity where the data is well-modeled.

#### 6.4 Top-Down Algorithm (`find_best_fanout_top_down`)

An alternative (used only experimentally) that grows the fanout tree greedily from the root. Each node independently decides whether to split. This can produce different results from the bottom-up approach since it makes local rather than global decisions.

#### 6.5 Fanout Tree for Existing Nodes (`find_best_fanout_existing_node`)

Used at runtime when a data node triggers a split. It differs from the bulk-load version in that:
- It works from an existing gapped array (using `const_iterator_type` to skip gaps) rather than a packed array.
- It uses `compute_expected_cost_from_existing` which iterates over the existing data node's structure.
- It uses the empirical insert fraction (`node->frac_inserts()`) rather than a configured expected fraction.

---

### 7. Splitting Mechanics

#### 7.1 Insert Failure Codes

The data node `insert()` returns failure codes to the top-level Alex class:

| Code | Meaning | Trigger |
|---|---|---|
| 0 | Success | Normal insert |
| -1 | Duplicate (no duplicates mode) | Key already exists |
| 1 | Significant cost deviation | `empirical_cost > 1.5 * expected_cost` AND `empirical_cost > kNodeLookupsWeight` |
| 2 | Catastrophic cost | `shifts_per_insert > 100` OR `expected_avg_shifts_ > 100` |
| 3 | Node too large | `num_keys > max_slots * kMinDensity_` |

#### 7.2 Split Decision in `Alex::insert()` (from `alex.h`)

When a failure code is received:

```cpp
// Determine optimal fanout using the fanout tree
int fanout_tree_depth = fanout_tree::find_best_fanout_existing_node<T, P>(
    parent, bucketID, stats_.num_keys, used_fanout_tree_nodes, max_fanout);
int best_fanout = 1 << fanout_tree_depth;

if (fanout_tree_depth == 0) {
    // Best action is to retrain without splitting
    leaf->resize(kMinDensity_, true, ...);  // force_retrain = true
    leaf->cost_ = tree_node.cost;
    leaf->expected_avg_exp_search_iterations_ = tree_node.expected_avg_search_iterations;
    leaf->expected_avg_shifts_ = tree_node.expected_avg_shifts;
    leaf->reset_stats();
    stats_.num_expand_and_retrains++;
} else {
    // Actually split
    bool should_split_downwards =
        (parent->num_children_ * best_fanout / (1 << leaf->duplication_factor_) > max_fanout
         || parent->level_ == superroot_->level_);
    if (should_split_downwards) {
        parent = split_downwards(parent, bucketID, ...);
    } else {
        split_sideways(parent, bucketID, ...);
    }
}
```

#### 7.3 Split Downwards (`split_downwards` in `alex.h`)

Creates a new model node that replaces the data node in the parent's children array. The data node's keys are distributed across multiple new child data nodes:

```cpp
model_node_type* split_downwards(...) {
  auto new_node = new model_node_type(leaf->level_, allocator_);
  new_node->num_children_ = fanout;  // = 2^fanout_tree_depth
  new_node->children_ = new AlexNode<T,P>*[fanout];
  
  // Compute the new model node's model from the parent's model
  // (rescaled to the leaf's bucket range)
  double left_boundary_value = (start_bucketID - parent->model_.b_) / parent->model_.a_;
  double right_boundary_value = (end_bucketID - parent->model_.b_) / parent->model_.a_;
  new_node->model_.a_ = 1.0 / (right_boundary_value - left_boundary_value) * fanout;
  new_node->model_.b_ = -new_node->model_.a_ * left_boundary_value;
  
  // Create child data nodes using fanout tree configuration
  create_new_data_nodes(leaf, new_node, fanout_tree_depth, used_fanout_tree_nodes);
  
  // Replace leaf with new_node in parent
  for (int i = start_bucketID; i < end_bucketID; i++) {
    parent->children_[i] = new_node;
  }
  delete_node(leaf);
}
```

This adds a new level to the tree hierarchy. The tree depth grows.

#### 7.4 Split Sideways (`split_sideways` in `alex.h`)

Expands the parent node's children array and replaces one data node pointer with multiple:

```cpp
void split_sideways(...) {
  int repeats = 1 << leaf->duplication_factor_;
  if (fanout > repeats) {
    // Need to expand parent to make room
    int expansion_factor = parent->expand(fanout_tree_depth - leaf->duplication_factor_);
    repeats *= expansion_factor;
    bucketID *= expansion_factor;
  }
  // Create new data nodes and assign to parent's children array
  create_new_data_nodes(leaf, parent, ...);
  delete_node(leaf);
}
```

This does NOT add a new tree level. It widens the parent instead. Sideways splits are preferred when the parent has room (would not exceed `max_fanout`).

#### 7.5 Split Upwards (experimental)

A more aggressive strategy that propagates splits upward through the tree. It splits model nodes as well, creating two halves of the internal node. This is controlled by `experimental_params_.allow_splitting_upwards` and uses `best_split_propagation()` to find the optimal level to stop propagating.

---

### 8. Lazy vs. Eager Retraining

#### 8.1 ALEX's Retraining Philosophy

ALEX is fundamentally lazy about model retraining. Models are NOT updated on every insert. Here is the complete picture:

**During normal inserts**: The model is never touched. Keys are inserted into whatever position the model predicts (corrected by exponential search to find the right sorted position), and elements are shifted to make room. The model becomes increasingly inaccurate.

**During resize (without force_retrain)**: For nodes with 50+ keys, the model is merely rescaled:
```cpp
this->model_.expand(new_data_capacity / data_capacity_);
```
This adjusts for the changed array size but does NOT correct accumulated model drift from inserts.

**During resize with force_retrain**: The model is rebuilt from scratch by iterating over all keys and running OLS:
```cpp
LinearModelBuilder<T> builder(&(this->model_));
for (...) builder.add(it.key(), i);
builder.build();
```

**During split**: New child data nodes are created with fresh models (either from the fanout tree's pre-computed models or from bulk loading).

#### 8.2 When Retraining Happens

ALEX tracks these events in stats:
```cpp
int num_expand_and_scales = 0;    // resizes without retraining
int num_expand_and_retrains = 0;  // resizes with retraining (fanout_tree_depth == 0)
```

The `fanout_tree_depth == 0` case is particularly interesting: the fanout tree optimizer determined that the best action is NOT to split into multiple children, but rather to keep the node whole and simply retrain its model. This is the "expand-and-retrain" path:
```cpp
if (fanout_tree_depth == 0) {
  leaf->resize(kMinDensity_, true, ...);  // force_retrain = true
  leaf->cost_ = tree_node.cost;
  leaf->expected_avg_exp_search_iterations_ = tree_node.expected_avg_search_iterations;
  leaf->expected_avg_shifts_ = tree_node.expected_avg_shifts;
  leaf->reset_stats();
}
```

The new expected cost and stats are stored as the baseline for future staleness comparison.

---

### 9. Model Staleness Tracking

#### 9.1 Runtime Counters

Every data node maintains:
```cpp
long long num_shifts_ = 0;
long long num_exp_search_iterations_ = 0;
int num_lookups_ = 0;
int num_inserts_ = 0;
int num_resizes_ = 0;
```

These accumulate during every operation. The exponential search method itself increments its counter at each doubling step. The insert method increments shift counts whenever elements are moved.

#### 9.2 Empirical Cost

```cpp
double empirical_cost() const {
  if (num_inserts_ + num_lookups_ == 0) return 0;
  double frac_inserts = num_inserts_ / (num_inserts_ + num_lookups_);
  return kExpSearchIterationsWeight * (num_exp_search_iterations_ / (num_inserts_ + num_lookups_))
       + kShiftsWeight * (num_shifts_ / num_inserts_) * frac_inserts;
}
```

This uses the same formula as expected cost but with empirical averages instead of statistical estimates. The insert fraction is also empirical (the actual ratio of inserts to total operations), NOT the configured `expected_insert_frac`.

#### 9.3 Significant Cost Deviation

```cpp
inline bool significant_cost_deviation() const {
  double emp_cost = empirical_cost();
  return this->model_.a_ != 0 
      && emp_cost > kNodeLookupsWeight 
      && emp_cost > 1.5 * this->cost_;
}
```

All three conditions must hold:
1. The model is non-degenerate (has a nonzero slope).
2. The empirical cost exceeds the cost of adding another tree level (20). If the node is already cheap, splitting would likely make things worse due to traversal overhead.
3. The empirical cost exceeds 1.5 times the baseline expected cost. The 1.5x multiplier provides hysteresis -- small fluctuations do not trigger splits.

The baseline `this->cost_` is set during bulk load or the last split/retrain.

#### 9.4 Catastrophic Cost

```cpp
inline bool catastrophic_cost() const {
  return this->model_.a_ != 0 
      && (shifts_per_insert() > 100 || expected_avg_shifts_ > 100);
}
```

This is checked in two places:
1. At expansion threshold (same as significant_cost_deviation).
2. Periodically during normal inserts, every 64th insert:
   ```cpp
   if (num_inserts_ % 64 == 0 && catastrophic_cost()) {
     return {2, -1};  // force split immediately
   }
   ```

This catches cases where the distribution has changed so dramatically that continuing to insert is extremely expensive (100+ shifts per insert means the model is essentially useless and the array is pathologically dense).

#### 9.5 Stats Reset

After any structural change (split or forced retrain), stats are reset:
```cpp
void reset_stats() {
  num_shifts_ = 0;
  num_exp_search_iterations_ = 0;
  num_lookups_ = 0;
  num_inserts_ = 0;
  num_resizes_ = 0;
}
```

And the expected cost baseline is updated from the fanout tree's computation:
```cpp
leaf->cost_ = tree_node.cost;
leaf->expected_avg_exp_search_iterations_ = tree_node.expected_avg_search_iterations;
leaf->expected_avg_shifts_ = tree_node.expected_avg_shifts;
```

---

### 10. Duplication Factor and Model Node Expansion

#### 10.1 The Pointer Duplication Scheme

Rather than having exactly one child pointer per model-predicted bucket, ALEX allows a child to occupy multiple consecutive slots:

```cpp
uint8_t duplication_factor_ = 0;  // child occupies 2^duplication_factor_ slots
```

For example, a model node with `num_children_ = 16` might have only 4 distinct children, each duplicated 4 times (`duplication_factor_ = 2`). This avoids creating intermediate model nodes when the model naturally groups keys into large clusters.

The model node's `get_child_node` simply clamps the prediction and indexes into the children array:
```cpp
inline AlexNode<T, P>* get_child_node(const T& key) {
  int bucketID = this->model_.predict(key);
  bucketID = std::min<int>(std::max<int>(bucketID, 0), num_children_ - 1);
  return children_[bucketID];
}
```

All duplicate pointers point to the same child, so the prediction just needs to land in the right range.

#### 10.2 Model Node Expansion

When a sideways split requires more room than the current duplication allows, the parent model node is expanded:

```cpp
int expand(int log2_expansion_factor) {
  int expansion_factor = 1 << log2_expansion_factor;
  int num_new_children = num_children_ * expansion_factor;
  auto new_children = new AlexNode<T, P>*[num_new_children];
  
  // Duplicate each child's pointers by expansion_factor
  int cur = 0;
  while (cur < num_children_) {
    AlexNode<T, P>* cur_child = children_[cur];
    int cur_child_repeats = 1 << cur_child->duplication_factor_;
    for (int i = expansion_factor * cur; i < expansion_factor * (cur + cur_child_repeats); i++) {
      new_children[i] = cur_child;
    }
    cur_child->duplication_factor_ += log2_expansion_factor;
    cur += cur_child_repeats;
  }
  
  children_ = new_children;
  num_children_ = num_new_children;
  this->model_.expand(expansion_factor);  // rescale model to match wider array
}
```

---

### 11. Key Domain Management and Root Expansion

#### 11.1 Out-of-Domain Tracking

ALEX maintains a "key domain" that defines the expected range of keys:

```cpp
struct InternalStats {
  T key_domain_min_, key_domain_max_;
  int num_keys_above_key_domain, num_keys_below_key_domain;
  int num_keys_at_last_right_domain_resize, num_keys_at_last_left_domain_resize;
};
static const int kMinOutOfDomainKeys = 5;
static const int kMaxOutOfDomainKeys = 1000;
static const int kOutOfDomainToleranceFactor = 2;
```

#### 11.2 When to Expand

```cpp
bool should_expand_right() const {
  return (!root_node_->is_leaf_ &&
          ((num_keys_above >= kMinOutOfDomainKeys &&
            num_keys_above >= kOutOfDomainToleranceFactor *
                (num_keys / num_keys_at_last_right_resize - 1)) ||
           num_keys_above >= kMaxOutOfDomainKeys));
}
```

Expansion happens when:
- At least 5 keys are out of domain AND the count is proportional to key growth since last resize, OR
- 1000+ keys are out of domain (hard limit).

#### 11.3 The `expand_root` Method

Root expansion grows the domain by a power-of-2 factor, either by expanding the root's children array (if room) or by creating a new root level above:

```cpp
void expand_root(T key, bool expand_left) {
  // Compute expansion_factor: power of 2 large enough to cover the new key
  if (root->num_children_ * expansion_factor <= max_fanout) {
    // Just expand the root's children array
    // Shift existing children and create new empty data nodes for the expanded range
  } else {
    // Create new root with expansion_factor children
    // Old root becomes one child, new empty data nodes fill the rest
  }
}
```

The new data nodes created for the expanded domain are bulk-loaded from the outermost existing data node's out-of-range keys.

---

### 12. Delete and Merge Operations

#### 12.1 Delete at the Data Node Level

Deletion reverses the gap-fill invariant:
```cpp
void erase_one_at(int pos) {
  T next_key = (pos == data_capacity_ - 1) ? kEndSentinel_ : key_slots_[pos + 1];
  key_slots_[pos] = next_key;
  unset_bit(pos);
  
  // Propagate gap-fill fix leftward
  pos--;
  while (pos >= 0 && !check_exists(pos)) {
    key_slots_[pos] = next_key;
    pos--;
  }
  
  num_keys_--;
  if (num_keys_ < contraction_threshold_) {
    resize(kMaxDensity_);
  }
}
```

The leftward propagation ensures all gaps preceding the deleted key are updated to point to the correct next key.

#### 12.2 Merge at the Tree Level

When a data node becomes empty, the `Alex::merge()` method attempts to consolidate:

```cpp
void merge(data_node_type* leaf, T key) {
  // Find adjacent sibling at same duplication level
  // If found, merge by:
  // 1. Redirect all parent pointers to the sibling
  // 2. Fix linked list pointers
  // 3. Increment sibling's duplication_factor_
  // 4. Delete the empty node
  
  // If merge consumes all children of a model node:
  // 1. Replace model node with the surviving data node
  // 2. Propagate upward if needed
}
```

Merging is conservative -- it only merges with an adjacent sibling that has the same duplication factor, and only when the current node is completely empty.

---

### 13. Complete Insert Path Summary

Tying everything together, the full insert path in ALEX:

1. **Domain check**: If key is outside `[key_domain_min_, key_domain_max_]`, increment out-of-domain counter. If threshold exceeded, `expand_root()`.

2. **Tree traversal** (`get_leaf`): Starting from `root_node_`, at each model node: predict bucket using `model_.predict(key)`, clamp to `[0, num_children_ - 1]`, follow child pointer. Repeat until reaching a leaf.

3. **Data node insert**:
   - Every 64th insert: check `catastrophic_cost()`.
   - At expansion threshold: check `significant_cost_deviation()`, `catastrophic_cost()`, size limit. If none trigger, `resize()` in-place.
   - `find_insert_position()`: Model predicts position, exponential search finds correct sorted position.
   - If predicted position is a gap: `insert_element_at()` -- place key, fill preceding gaps.
   - If predicted position is occupied: `insert_using_shifts()` -- find `closest_gap()` using bitmap, shift elements toward the gap, insert.

4. **Handle structural changes** (if data node returns failure):
   - Trace traversal path to find parent.
   - Use fanout tree to find optimal split configuration.
   - If `fanout_tree_depth == 0`: expand-and-retrain (resize with forced model retrain).
   - If `fanout_tree_depth > 0`: split downwards (new model node) or sideways (expand parent), creating new data nodes with fresh models.
   - Retry insert in the new leaf.

---

### 14. Key Design Principles

1. **Simple models, smart placement**: Linear models are trivially cheap to evaluate. The real intelligence is in how keys are placed in gapped arrays and how the cost model drives structural decisions.

2. **Lazy by default, eager when necessary**: Models are not retrained until empirical cost deviates significantly. This amortizes retraining cost across many inserts.

3. **Cost-driven adaptation**: Every structural decision (split vs. retrain, fanout size, downward vs. sideways) is guided by a unified cost model that balances search cost, shift cost, traversal cost, and memory cost.

4. **Gap-fill invariant**: The insight that filling gaps with the next key maintains sort order is what makes the gapped array work seamlessly with standard search algorithms.

5. **Exponential search bridges model and reality**: O(log(error)) correction means the system degrades gracefully -- a good model gives near-O(1) lookups, while a degraded model still works correctly, just slower.

6. **Non-uniform fanout via merging**: The fanout tree's upward merge phase creates uneven splits where the data warrants it, giving coarser granularity for well-modeled regions and finer granularity for harder regions.
agentId: a788838 (for resuming to continue this agent's work if needed)

---

### Comprehensive PGM-Index Analysis {#pgm-full-analysis}



## Complete Technical Analysis: PGM-Index Codebase

I have read all three core PGM-Index files from your local copy at `/Users/pranshulakhotia/Desktop/8 sem/learned-indexing/third_party/pgm-index/include/pgm/`, as well as your DA-Tree implementation files. Below is the full analysis.

---

### PART 1: THE OPTIMAL PIECEWISE LINEAR MODEL

**File:** `/Users/pranshulakhotia/Desktop/8 sem/learned-indexing/third_party/pgm-index/include/pgm/piecewise_linear_model.hpp`

This file contains the intellectual core of the entire PGM-Index: an O(n) streaming algorithm that produces the **provably minimum number of linear segments** to approximate a sorted key-to-rank mapping within a hard error bound epsilon.

#### 1.1 Type System and Precision Strategy

The very first design decision is about numerical precision:

```cpp
template<typename T>
using LargeSigned = typename std::conditional_t<std::is_floating_point_v<T>,
                                                long double,
                                                std::conditional_t<(sizeof(T) < 8), int64_t, __int128>>;
```

For your `uint64_t` keys, this selects `__int128` as the internal arithmetic type. This is critical: all slope comparisons inside the algorithm are performed using exact integer arithmetic. No floating-point is used until the final conversion step when a segment is emitted. The significance of this choice cannot be overstated -- it means the segment boundary decisions are **numerically exact**. There is zero rounding error in the decision of whether a point fits inside the current segment or not.

Contrast this with your DA-Tree `LinearModel::train()`:

```cpp
double sum_x = 0.0, sum_y = 0.0, sum_xy = 0.0, sum_xx = 0.0;
// ...
double denom = dn * sum_xx - sum_x * sum_x;
if (denom == 0.0) { ... }
```

That `denom == 0.0` check is fragile. For keys close together relative to `key_min`, the double-precision subtraction `dn * sum_xx - sum_x * sum_x` can suffer catastrophic cancellation, producing a near-zero denominator that is not exactly zero but produces a wildly inaccurate slope.

#### 1.2 The Internal Geometry Types

```cpp
struct Slope {
    SX dx{};  // __int128 for uint64_t keys
    SY dy{};  // __int128 for size_t positions

    bool operator<(const Slope &p) const { return dy * p.dx < dx * p.dy; }
    bool operator>(const Slope &p) const { return dy * p.dx > dx * p.dy; }
    bool operator==(const Slope &p) const { return dy * p.dx == dx * p.dy; }
    bool operator!=(const Slope &p) const { return dy * p.dx != dx * p.dy; }
    explicit operator long double() const { return dy / (long double) dx; }
};

struct Point {
    X x{};
    Y y{};
    Slope operator-(const Point &p) const { return {SX(x) - p.x, SY(y) - p.y}; }
};
```

A `Slope` is stored as a numerator/denominator pair `(dy, dx)` rather than a single floating-point value. Comparison `a/b < c/d` is implemented as `a*d < c*b`, which is exact for integers. The conversion to `long double` only happens in the `explicit operator` -- and that operator is only called at the very end, when extracting the final segment parameters. Throughout the entire segment-construction loop, all decisions are made using exact cross-multiplication.

The `cross()` function computes the cross product of vectors OA and OB:

```cpp
auto cross(const Point &O, const Point &A, const Point &B) const {
    auto OA = A - O;
    auto OB = B - O;
    return OA.dx * OB.dy - OA.dy * OB.dx;
}
```

This returns a signed area. Positive means B is counter-clockwise from A relative to O, negative means clockwise, zero means collinear. This is the standard computational geometry primitive for convex hull construction, but here it operates in `__int128` precision.

#### 1.3 The State Machine: Five Data Members

```cpp
const Y epsilon;                 // the hard error bound
std::vector<Point> lower;        // lower convex hull
std::vector<Point> upper;        // upper convex hull
X first_x = 0;                  // first key in current segment
X last_x = 0;                   // most recent key added
size_t lower_start = 0;         // active start index in lower hull
size_t upper_start = 0;         // active start index in upper hull
size_t points_in_hull = 0;      // count of points in current segment
Point rectangle[4];             // the feasibility quadrilateral
```

The `rectangle[4]` array is the heart of the algorithm. These four points define a quadrilateral in (x, y) space that encodes the range of feasible linear functions. Any line that passes through the interior of this quadrilateral satisfies the epsilon constraint for all points seen so far. The four corners are:

- `rectangle[0]`: upper point on the minimum-slope boundary (upper-left of the feasibility region)
- `rectangle[1]`: lower point on the maximum-slope boundary (lower-left)
- `rectangle[2]`: lower point on the minimum-slope boundary (lower-right)
- `rectangle[3]`: upper point on the maximum-slope boundary (upper-right)

The two lines defined by `(rectangle[0], rectangle[2])` and `(rectangle[1], rectangle[3])` form the minimum and maximum feasible slopes respectively. As long as these two lines have not crossed (i.e., min_slope <= max_slope), there exists at least one valid linear function for the current segment.

#### 1.4 The add_point() Algorithm -- Complete Walkthrough

This is the core of the shrinking cone technique. I will trace through every branch.

**Step 1: Tolerance band creation (lines 100-104)**

```cpp
last_x = x;
auto max_y = std::numeric_limits<Y>::max();
auto min_y = std::numeric_limits<Y>::lowest();
Point p1{x, y >= max_y - epsilon ? max_y : y + epsilon};
Point p2{x, y <= min_y + epsilon ? min_y : y - epsilon};
```

For each data point `(x, y)` -- where `x` is the key value and `y` is its rank/position -- two points are created. `p1 = (x, y + epsilon)` is the upper tolerance boundary, and `p2 = (x, y - epsilon)` is the lower tolerance boundary. Any valid linear function must pass between `p2` and `p1` at position `x`. The overflow checks prevent wrapping for values near the type boundaries.

**Step 2: First point initialization (lines 106-117)**

```cpp
if (points_in_hull == 0) {
    first_x = x;
    rectangle[0] = p1;
    rectangle[1] = p2;
    upper.clear();
    lower.clear();
    upper.push_back(p1);
    lower.push_back(p2);
    upper_start = lower_start = 0;
    ++points_in_hull;
    return true;
}
```

For the very first point, the feasibility region is unbounded -- any slope is valid as long as the line passes between `p2` and `p1` at this x-coordinate. The rectangle corners are initialized with `p1` and `p2`, and the convex hulls start with one point each.

**Step 3: Second point -- establish initial slopes (lines 119-126)**

```cpp
if (points_in_hull == 1) {
    rectangle[2] = p2;
    rectangle[3] = p1;
    upper.push_back(p1);
    lower.push_back(p2);
    ++points_in_hull;
    return true;
}
```

With two points, the feasibility region becomes a finite cone. The minimum feasible slope runs from `rectangle[0]` (the first point's upper tolerance) down to `rectangle[2]` (the second point's lower tolerance). The maximum feasible slope runs from `rectangle[1]` (the first point's lower tolerance) up to `rectangle[3]` (the second point's upper tolerance). This forms the initial "cone" that will shrink as more points are added.

**Step 4: The feasibility check -- does the point fit? (lines 128-136)**

```cpp
auto slope1 = rectangle[2] - rectangle[0];   // min feasible slope direction
auto slope2 = rectangle[3] - rectangle[1];   // max feasible slope direction
bool outside_line1 = p1 - rectangle[2] < slope1;
bool outside_line2 = p2 - rectangle[3] > slope2;

if (outside_line1 || outside_line2) {
    points_in_hull = 0;
    return false;  // SEGMENT BREAK
}
```

This is the critical decision point. `slope1` is the direction vector of the minimum feasible slope line (from `rectangle[0]` to `rectangle[2]`). The check `p1 - rectangle[2] < slope1` asks: "Is the upper tolerance point of the new key below the minimum-slope line?" If yes, then even the most generous interpretation (using the upper tolerance) cannot be reached by any feasible line -- the point is too far below. Similarly, `outside_line2` checks if the lower tolerance point is above the maximum-slope line.

When either condition is true, the current segment cannot accommodate this point. The function returns `false`, signaling `make_segmentation()` to emit the current segment and start a new one with this point.

The geometric interpretation: the "cone" of feasible lines, projected forward to the new x-coordinate, defines a vertical interval. If neither `p1` nor `p2` overlaps with this interval, no valid line exists.

**Step 5: Tightening the maximum slope (lines 138-160)**

```cpp
if (p1 - rectangle[1] < slope2) {
    // The new point's upper tolerance is BELOW the max-slope line
    // This means the max slope must decrease

    // Walk the lower hull to find the new extreme constraint
    auto min = lower[lower_start] - p1;
    auto min_i = lower_start;
    for (auto i = lower_start + 1; i < lower.size(); i++) {
        auto val = lower[i] - p1;
        if (val > min)
            break;
        min = val;
        min_i = i;
    }

    // Update the rectangle: the max-slope line now runs from
    // lower[min_i] to p1
    rectangle[1] = lower[min_i];
    rectangle[3] = p1;
    lower_start = min_i;

    // Update upper convex hull (remove points that are no longer extreme)
    auto end = upper.size();
    for (; end >= upper_start + 2 && cross(upper[end - 2], upper[end - 1], p1) <= 0; --end)
        continue;
    upper.resize(end);
    upper.push_back(p1);
}
```

The condition `p1 - rectangle[1] < slope2` means: "The slope from `rectangle[1]` to the new `p1` is less than the current max slope." This means the new point forces the maximum feasible slope to decrease. The algorithm must find the tightest constraint.

The inner loop walks the **lower** convex hull to find the point that, when connected to `p1`, gives the smallest slope. This is the new maximum-slope constraint. Because the lower hull is convex, the slopes from its points to `p1` form a unimodal sequence, so the search terminates early when the slope starts increasing (`val > min`).

The convex hull update at the end removes points from the upper hull that are no longer extreme after adding `p1`. The cross product check `cross(upper[end-2], upper[end-1], p1) <= 0` removes points that create a clockwise turn (i.e., are interior to the hull with `p1` added).

**Step 6: Tightening the minimum slope (lines 162-184)**

```cpp
if (p2 - rectangle[0] > slope1) {
    // The new point's lower tolerance is ABOVE the min-slope line
    // This means the min slope must increase

    // Walk the upper hull to find the new extreme constraint
    auto max = upper[upper_start] - p2;
    auto max_i = upper_start;
    for (auto i = upper_start + 1; i < upper.size(); i++) {
        auto val = upper[i] - p2;
        if (val < max)
            break;
        max = val;
        max_i = i;
    }

    rectangle[0] = upper[max_i];
    rectangle[2] = p2;
    upper_start = max_i;

    // Update lower convex hull
    auto end = lower.size();
    for (; end >= lower_start + 2 && cross(lower[end - 2], lower[end - 1], p2) >= 0; --end)
        continue;
    lower.resize(end);
    lower.push_back(p2);
}
```

This is the mirror image of Step 5. If the lower tolerance of the new point is above the min-slope line, the minimum feasible slope must increase. The algorithm walks the upper hull to find the tightest new constraint and updates the lower convex hull.

**The key invariant maintained:** After processing each point, `rectangle` defines the tightest feasibility cone. The slopes of lines `(rectangle[0], rectangle[2])` and `(rectangle[1], rectangle[3])` bound the feasible slope range from below and above respectively. The upper and lower convex hulls store the history of tolerance points needed for future tightening operations.

**Amortized O(n) complexity:** Each point is added to a convex hull at most once and removed at most once. The inner loops in Steps 5 and 6 that walk the hulls are amortized O(1) per point because each point visited is either the final answer or is permanently pruned. The `lower_start` and `upper_start` indices ensure that pruned prefixes are never revisited.

#### 1.5 The CanonicalSegment

When a segment break occurs, `get_segment()` captures the feasibility rectangle:

```cpp
CanonicalSegment get_segment() {
    if (points_in_hull == 1)
        return CanonicalSegment(rectangle[0], rectangle[1], first_x);
    return CanonicalSegment(rectangle, first_x);
}
```

The `CanonicalSegment` stores the full rectangle plus the first x-coordinate. This representation is "canonical" because it encodes the complete set of valid (slope, intercept) pairs for this segment, not just one specific line.

**Extracting a concrete segment -- `get_floating_point_segment()`:**

```cpp
std::pair<long double, SY> get_floating_point_segment(const X &origin) const {
    if (one_point())
        return {0, (rectangle[0].y + rectangle[1].y) / 2};

    if constexpr (std::is_integral_v<X> && std::is_integral_v<Y>) {
        auto slope = rectangle[3] - rectangle[1];   // max-slope direction
        auto intercept_n = slope.dy * (SX(origin) - rectangle[1].x);
        auto intercept_d = slope.dx;
        auto rounding_term = ((intercept_n < 0) ^ (intercept_d < 0) ? -1 : +1) * intercept_d / 2;
        auto intercept = (intercept_n + rounding_term) / intercept_d + rectangle[1].y;
        return {static_cast<long double>(slope), intercept};
    }

    auto[i_x, i_y] = get_intersection();
    auto[min_slope, max_slope] = get_slope_range();
    auto slope = (min_slope + max_slope) / 2.;
    auto intercept = i_y - (i_x - origin) * slope;
    return {slope, intercept};
}
```

For the integer path (which is the path your `uint64_t` data takes), the algorithm selects the **maximum slope** line -- the line through `rectangle[1]` and `rectangle[3]`. This is not the midpoint or the least-squares line; it is one specific edge of the feasibility polygon. Any slope in the feasible range would work equally well (all guarantee error <= epsilon), so the choice is arbitrary. The max-slope is chosen because it can be computed with integer arithmetic and simple rounding.

The rounding term `((intercept_n < 0) ^ (intercept_d < 0) ? -1 : +1) * intercept_d / 2` implements "round to nearest" for integer division, avoiding the bias of truncation.

For the floating-point path, the algorithm uses the midpoint of the feasible slope range instead, which minimizes the maximum prediction error within the segment (it centers the line within the feasibility region).

**`get_slope_range()`:**

```cpp
std::pair<long double, long double> get_slope_range() const {
    if (one_point())
        return {0, 1};
    auto min_slope = static_cast<long double>(rectangle[2] - rectangle[0]);
    auto max_slope = static_cast<long double>(rectangle[3] - rectangle[1]);
    return {min_slope, max_slope};
}
```

This converts the Slope direction vectors to `long double` for external consumption. The invariant is always `min_slope <= max_slope` -- if they ever cross, the segment would have been broken.

**`get_intersection()`:**

```cpp
std::pair<long double, long double> get_intersection() const {
    auto &p0 = rectangle[0];
    auto &p1 = rectangle[1];
    auto &p2 = rectangle[2];
    auto &p3 = rectangle[3];
    auto slope1 = p2 - p0;
    auto slope2 = p3 - p1;

    if (one_point() || slope1 == slope2)
        return {p0.x, p0.y};

    auto p0p1 = p1 - p0;
    auto a = slope1.dx * slope2.dy - slope1.dy * slope2.dx;
    auto b = (p0p1.dx * slope2.dy - p0p1.dy * slope2.dx) / static_cast<long double>(a);
    auto i_x = p0.x + b * slope1.dx;
    auto i_y = p0.y + b * slope1.dy;
    return {i_x, i_y};
}
```

This computes the intersection point of the min-slope and max-slope lines -- the apex of the feasibility cone. This is used only in the floating-point path of `get_floating_point_segment()`.

#### 1.6 The make_segmentation() Orchestrator

```cpp
template<typename Fin, typename Fout>
size_t make_segmentation(size_t n, size_t start, size_t end, size_t epsilon, Fin in, Fout out) {
    using K = typename std::invoke_result_t<Fin, size_t>;
    size_t c = 0;
    OptimalPiecewiseLinearModel<K, size_t> opt(epsilon);

    auto add_point = [&](K x, size_t y) {
        if (!opt.add_point(x, y)) {
            out(opt.get_segment());   // emit completed segment
            opt.add_point(x, y);      // start new segment with this point
            ++c;
        }
    };

    add_point(in(start), start);
    for (size_t i = start + 1; i < end - 1; ++i) {
        if (in(i) == in(i - 1)) {
            // Duplicate key handling: skip duplicates but insert
            // in(i)+1 mapped to rank i to handle lookups between duplicates
            if constexpr (std::is_floating_point_v<K>) {
                K next;
                if ((next = std::nextafter(in(i), std::numeric_limits<K>::infinity())) < in(i + 1))
                    add_point(next, i);
            } else {
                if (in(i) + 1 < in(i + 1))
                    add_point(in(i) + 1, i);
            }
        } else {
            add_point(in(i), i);
        }
    }
    if (end >= start + 2 && in(end - 1) != in(end - 2))
        add_point(in(end - 1), end - 1);

    // Sentinel: map values beyond the last key to n
    if (end == n) {
        if constexpr (std::is_floating_point_v<K>)
            add_point(std::nextafter(in(n - 1), std::numeric_limits<K>::infinity()), n);
        else
            add_point(in(n - 1) + 1, n);
    }

    out(opt.get_segment());
    return ++c;
}
```

The duplicate handling is subtle. When consecutive keys are equal (same x, different ranks), the algorithm skips them but inserts a synthetic point at `x+1` mapped to the rank of the last duplicate. This ensures that a lookup for any value between two distinct key values returns the correct rank. Without this, the piecewise linear approximation could assign incorrect ranks to values in gaps between key runs.

The sentinel point at the end (`in(n-1) + 1` mapped to `n`) ensures that any key greater than the largest key in the dataset maps to position `n`, which is the correct "not found" position for a lower_bound search.

**Parallel segmentation:**

```cpp
template<typename Fin, typename Fout>
size_t make_segmentation_par(size_t n, size_t epsilon, Fin in, Fout out) {
    auto parallelism = std::min(std::min(omp_get_num_procs(), omp_get_max_threads()), 20);
    auto chunk_size = n / parallelism;

    if (parallelism == 1 || n < 1ull << 15)
        return make_segmentation(n, epsilon, in, out);

    // Each thread produces its own vector of CanonicalSegments
    std::vector<std::vector<canonical_segment>> results(parallelism);

    #pragma omp parallel for reduction(+:c) num_threads(parallelism)
    for (auto i = 0; i < parallelism; ++i) {
        auto first = i * chunk_size;
        auto last = i == parallelism - 1 ? n : first + chunk_size;
        // Adjust boundaries to avoid splitting within duplicate runs
        if (first > 0) {
            for (; first < last; ++first)
                if (in(first) != in(first - 1))
                    break;
            if (first == last)
                continue;
        }
        c += make_segmentation(n, first, last, epsilon, in_fun, out_fun);
    }
    // Concatenate results from all threads
    for (auto &v : results)
        for (auto &cs : v)
            out(cs);
    return c;
}
```

The boundary adjustment is important: each chunk must start at a point where the key value changes (not in the middle of a duplicate run), otherwise the segments at chunk boundaries would have incorrect rank mappings. The `first` pointer advances past any duplicates shared with the previous chunk.

---

### PART 2: THE RECURSIVE INDEX STRUCTURE

**File:** `/Users/pranshulakhotia/Desktop/8 sem/learned-indexing/third_party/pgm-index/include/pgm/pgm_index.hpp`

#### 2.1 Template Parameters and Storage Layout

```cpp
template<typename K, size_t Epsilon = 64, size_t EpsilonRecursive = 4, typename Floating = float>
class PGMIndex {
protected:
    size_t n;                           // total number of indexed keys
    K first_key;                        // smallest key (for clamping)
    std::vector<Segment> segments;      // ALL segments from ALL levels, concatenated
    std::vector<size_t> levels_offsets; // [0, level0_end, level1_end, ...]
};
```

The entire multi-level structure is stored in **one contiguous vector**. `levels_offsets` records where each level begins and ends within that vector. This is a fundamental difference from your DA-Tree, which allocates separate `DAInnerNode` and `DALeafNode` objects linked by pointers. The PGM layout means:

- Zero pointer chasing during traversal
- Sequential memory access patterns that are friendly to hardware prefetchers
- The entire index can be serialized with a single `memcpy`

The space reservation heuristic is `segments.reserve(n / (epsilon * epsilon))`. For Epsilon=64, this reserves space for approximately `n/4096` segments. The actual number will depend on data distribution, but this is a reasonable upper bound for most real-world datasets.

#### 2.2 The Segment Struct -- 16 Bytes Packed

```cpp
#pragma pack(push, 1)
struct Segment {
    K key;              // 8 bytes for uint64_t -- first key of segment
    Floating slope;     // 4 bytes (float) -- slope of the linear model
    uint32_t intercept; // 4 bytes -- intercept of the linear model
    // Total: 16 bytes per segment for uint64_t keys

    Segment() = default;

    Segment(K key, Floating slope, uint32_t intercept)
        : key(key), slope(slope), intercept(intercept) {};

    explicit Segment(const typename internal::OptimalPiecewiseLinearModel<K, size_t>::CanonicalSegment &cs)
        : key(cs.get_first_x()) {
        auto[cs_slope, cs_intercept] = cs.get_floating_point_segment(key);
        if (cs_intercept > std::numeric_limits<decltype(intercept)>::max())
            throw std::overflow_error("Change the type of Segment::intercept to uint64");
        if (cs_intercept < 0)
            throw std::overflow_error("Unexpected intercept < 0");
        slope = cs_slope;
        intercept = cs_intercept;
    }

    inline size_t operator()(const K &k) const {
        size_t pos;
        if constexpr (std::is_same_v<K, int64_t> || std::is_same_v<K, int32_t>)
            pos = size_t(slope * double(std::make_unsigned_t<K>(k) - key));
        else
            pos = size_t(slope * double(k - key));
        return pos + intercept;
    }
};
#pragma pack(pop)
```

The prediction formula is: `pos = slope * (k - key) + intercept`. The subtraction `k - key` uses the segment's first key as an origin, which is the same trick your DA-Tree uses with `key_min`. But there is a key difference: PGM uses `float` (4 bytes) for the slope, while your DA-Tree uses `double` (8 bytes). PGM can get away with `float` because the error bound is already guaranteed by construction -- even if `float` rounding adds a small error, the segment boundaries were chosen conservatively enough (within the epsilon cone) that the total error stays within bounds.

The `#pragma pack(push, 1)` eliminates padding between fields. Without it, the compiler might add 4 bytes of padding after `slope` on some platforms. For 3M segments at leaf level, this saves 12 MB.

The `operator<` overloads enable binary search / `std::upper_bound` over segment arrays using just the `key` field:

```cpp
friend inline bool operator<(const Segment &s, const K &k) { return s.key < k; }
friend inline bool operator<(const K &k, const Segment &s) { return k < s.key; }
friend inline bool operator<(const Segment &s, const Segment &t) { return s.key < t.key; }
```

#### 2.3 The Build Process -- Level-by-Level Construction

```cpp
template<typename RandomIt>
static void build(RandomIt first, RandomIt last,
                  size_t epsilon, size_t epsilon_recursive,
                  std::vector<Segment> &segments,
                  std::vector<size_t> &levels_offsets) {
    auto n = (size_t) std::distance(first, last);
    if (n == 0) return;

    levels_offsets.push_back(0);
    segments.reserve(n / (epsilon * epsilon));

    if (*std::prev(last) == sentinel)
        throw std::invalid_argument("The value " + std::to_string(sentinel) + " is reserved.");

    auto build_level = [&](auto epsilon, auto in_fun, auto out_fun, size_t last_n) {
        auto n_segments = internal::make_segmentation_par(last_n, epsilon, in_fun, out_fun);
        if (segments.back() == sentinel)
            --n_segments;
        else {
            if (segments.back()(sentinel - 1) < last_n)
                segments.emplace_back(*std::prev(last) + 1, 0, last_n);
            segments.emplace_back(sentinel, 0, last_n);
        }
        return n_segments;
    };

    // Level 0: segment the raw data with Epsilon
    auto in_fun = [&](auto i) { return K(first[i]); };
    auto out_fun = [&](auto cs) { segments.emplace_back(cs); };
    auto last_n = build_level(epsilon, in_fun, out_fun, n);
    levels_offsets.push_back(segments.size());

    // Levels 1+: recursively segment the segments themselves
    while (epsilon_recursive && last_n > 1) {
        auto offset = levels_offsets[levels_offsets.size() - 2];
        auto in_fun_rec = [&](auto i) { return segments[offset + i].key; };
        last_n = build_level(epsilon_recursive, in_fun_rec, out_fun, last_n);
        levels_offsets.push_back(segments.size());
    }
}
```

The recursion is the signature feature of PGM. After building the leaf-level segments (which approximate key-to-rank), the algorithm treats the segment keys as a new sorted sequence and builds another layer of segments on top of them. This continues until only one segment remains at the top level.

With 200M keys and Epsilon=64:
- Level 0: ~200M / 64 = ~3.1M segments (each covering ~64 keys)
- Level 1 (EpsilonRecursive=4): ~3.1M / 4 = ~780K segments
- Level 2: ~780K / 4 = ~195K segments
- Level 3: ~195K / 4 = ~49K segments
- Level 4: ~49K / 4 = ~12K segments
- Level 5: ~12K / 4 = ~3K segments
- ...continues until 1 segment

This is approximately 8-9 levels. Each level search examines at most `2 * EpsilonRecursive + 2 = 10` segments.

The sentinel handling is important: each level ends with a segment whose key is `sentinel` (max uint64_t or infinity). This acts as a boundary guard so that `std::next(it)` is always valid when evaluating a segment -- the algorithm uses `std::next(it)->intercept` as an upper bound on the predicted position.

#### 2.4 The Search Algorithm

```cpp
ApproxPos search(const K &key) const {
    auto k = std::max(first_key, key);
    auto it = segment_for_key(k);
    auto pos = std::min<size_t>((*it)(k), std::next(it)->intercept);
    auto lo = PGM_SUB_EPS(pos, Epsilon);
    auto hi = PGM_ADD_EPS(pos, Epsilon, n);
    return {pos, lo, hi};
}
```

The macros expand to:
- `lo = pos <= Epsilon ? 0 : pos - Epsilon`
- `hi = pos + Epsilon + 2 >= n ? n : pos + Epsilon + 2`

The `+2` in `hi` accounts for rounding in the segment prediction. The returned `ApproxPos` contains exactly the information needed for a final binary search over the data array: search `data[lo..hi)` for the key.

**`segment_for_key()` -- the top-down traversal:**

```cpp
auto segment_for_key(const K &key) const {
    if constexpr (EpsilonRecursive == 0) {
        // No recursion: binary search over all leaf segments
        return std::prev(std::upper_bound(
            segments.begin(), segments.begin() + segments_count(), key));
    }

    // Start at the top level
    auto it = segments.begin() + *(levels_offsets.end() - 2);
    for (auto l = int(height()) - 2; l >= 0; --l) {
        auto level_begin = segments.begin() + levels_offsets[l];
        auto pos = std::min<size_t>((*it)(key), std::next(it)->intercept);
        auto lo = level_begin + PGM_SUB_EPS(pos, EpsilonRecursive + 1);

        static constexpr size_t linear_search_threshold = 8 * 64 / sizeof(Segment);
        if constexpr (EpsilonRecursive <= linear_search_threshold) {
            // Linear scan for small epsilon (cache-friendly)
            for (; std::next(lo)->key <= key; ++lo)
                continue;
            it = lo;
        } else {
            // Binary search for large epsilon
            auto level_size = levels_offsets[l + 1] - levels_offsets[l] - 1;
            auto hi = level_begin + PGM_ADD_EPS(pos, EpsilonRecursive, level_size);
            it = std::prev(std::upper_bound(lo, hi, key));
        }
    }
    return it;
}
```

At each level, the current segment predicts the position of the target segment at the next level down. The search window is `[pos - EpsilonRecursive - 1, pos + EpsilonRecursive + 2]`. For the default `EpsilonRecursive = 4`, this window is at most 11 segments.

The compile-time decision between linear and binary search is based on `linear_search_threshold = 8 * 64 / sizeof(Segment) = 512 / 16 = 32`. Since `EpsilonRecursive = 4` is well below 32, linear search is used. This is faster than binary search for small ranges because:
1. No branch mispredictions (just a sequential comparison loop)
2. The segments are contiguous in memory, so the prefetcher loads them automatically
3. The loop body is a single comparison with no index arithmetic

---

### PART 3: THE DYNAMIC VARIANT

**File:** `/Users/pranshulakhotia/Desktop/8 sem/learned-indexing/third_party/pgm-index/include/pgm/pgm_index_dynamic.hpp`

#### 3.1 The LSM-Tree Architecture

```cpp
template<typename K, typename V, typename PGMType = PGMIndex<K, 16>>
class DynamicPGMIndex {
    const uint8_t base;            // base^i is max size of level i (default 8)
    const uint8_t min_level;       // levels 0..min_level combined as buffer
    const uint8_t min_index_level; // PGM index built only for levels >= this
    size_t buffer_max_size;        // total buffer capacity
    uint8_t used_levels;           // highest non-empty level + 1
    std::vector<Level> levels;     // Level = std::vector<Item>, sorted arrays
    std::vector<PGMType> pgms;     // PGM indexes, one per large level
};
```

The key configuration defaults are:
- `base = 8`: Each level can hold 8x more than the previous
- `min_level = ceil_log_base(128) - 1`: The buffer (combined smallest levels) holds ~128 elements
- `min_index_level = ceil_log_base(2^24)`: PGM indexes are built only for levels with more than ~16M items

`max_size()` computes level capacity:
```cpp
size_t max_size(uint8_t level) const {
    return size_t(1) << (level * ceil_log2(base));
}
```
For base=8: level 0 = 8, level 1 = 64, level 2 = 512, level 3 = 4096, level 4 = 32768, etc.

This is fundamentally different from the DA-Tree's B-tree structure. The DA-Tree has one tree with in-place modifications. The DynamicPGMIndex has multiple independent sorted arrays that are periodically merged.

#### 3.2 Insert: The Cascade Merge

```cpp
void insert(const Item &new_item) {
    auto insertion_point = lower_bound_bl(
        level(min_level).begin(), level(min_level).end(), new_item);

    // Case 1: Key already exists in buffer -- update in place
    if (insertion_point != level(min_level).end() && *insertion_point == new_item) {
        *insertion_point = new_item;
        return;
    }

    // Case 2: Buffer has room -- insert directly
    if (level(min_level).size() < buffer_max_size) {
        level(min_level).insert(insertion_point, new_item);
        used_levels = used_levels == min_level ? min_level + 1 : used_levels;
        return;
    }

    // Case 3: Buffer full -- find target level with capacity
    size_t slots_required = buffer_max_size + 1;
    uint8_t i;
    for (i = min_level + 1; i < used_levels; ++i) {
        auto slots_left_in_level = max_size(i) - level(i).size();
        if (slots_required <= slots_left_in_level)
            break;
        slots_required += level(i).size();
    }

    auto need_new_level = i == used_levels;
    if (need_new_level) {
        ++used_levels;
        levels.emplace_back();
        if (i - min_index_level >= int(pgms.size()))
            pgms.emplace_back();
    }

    pairwise_merge(new_item, i, slots_required, insertion_point);
}
```

The cascade merge (`pairwise_merge`) is the expensive path. It merges levels 0 through `target` into level `target`:

```cpp
void pairwise_merge(const Item &new_item, uint8_t target, size_t size_hint,
                    typename Level::iterator insertion_point) {
    Level tmp_a(size_hint + level(target).size());
    Level tmp_b(size_hint + level(target).size());

    // Insert new_item in sorted position in the buffer copy
    auto alternate = true;
    auto it = std::move(level(min_level).begin(), insertion_point, tmp_a.begin());
    *it++ = new_item;
    it = std::move(insertion_point, level(min_level).end(), it);
    auto tmp_size = std::distance(tmp_a.begin(), it);

    // Cascade merge through intermediate levels
    uint8_t merge_limit = level(target).empty() ? target - 1 : target;
    for (uint8_t i = 1 + min_level; i <= merge_limit; ++i, alternate = !alternate) {
        // Merge current accumulated result with level i
        auto can_delete_permanently = i == used_levels - 1;
        if (can_delete_permanently)
            out_end = merge<true, true>(tmp_begin, tmp_end, level(i).begin(),
                                        level(i).end(), out_begin);
        else
            out_end = merge<false, true>(tmp_begin, tmp_end, level(i).begin(),
                                         level(i).end(), out_begin);

        // Clear the merged level
        level(i).clear();
        if (i >= max_fully_allocated_level())
            level(i).shrink_to_fit();
        if (has_pgm(i))
            pgm(i) = PGMType();
    }

    level(min_level).clear();
    level(target) = std::move(alternate ? tmp_a : tmp_b);
    level(target).resize(tmp_size);

    // Rebuild PGM index for the target level
    if (has_pgm(target))
        pgm(target) = PGMType(level(target).begin(), level(target).end());
}
```

The double-buffering (`tmp_a` / `tmp_b` with `alternate` flag) avoids allocating a new vector for each pairwise merge step. The template parameter `SkipDeleted` on the merge function controls whether tombstones are resolved at this level -- they can only be permanently deleted at the highest occupied level, since a live entry in a lower level might shadow the tombstone.

The amortized cost of insertion is O(n/B) where B is the base, because each element participates in a merge at level i approximately once every `base^i` insertions. The PGM rebuild at the end of `pairwise_merge` is O(level_size) but happens infrequently for large levels.

#### 3.3 Delete: Tombstone Mechanism

```cpp
void erase(const K &key) { insert(Item(key)); }
```

Deletion is implemented by inserting a tombstone. The `Item(key)` constructor (without a value) creates a deleted item:

```cpp
// ItemA (for arithmetic/pointer values):
explicit ItemA(const K &key) : first(key), second(tombstone) {}
bool deleted() const { return this->second == tombstone; }

// ItemB (for complex values):
explicit ItemB(const K &key) : flag(true), first(key), second() {}
bool deleted() const { return flag; }
```

`ItemA` uses a sentinel value (`std::numeric_limits<V>::max()`) as tombstone, while `ItemB` uses an explicit boolean flag. The type selection happens at compile time:

```cpp
using Item = std::conditional_t<
    std::is_pointer_v<V> || std::is_arithmetic_v<V>, ItemA, ItemB>;
```

Both items are packed with `#pragma pack(push, 1)` to minimize memory waste.

#### 3.4 Find: Multi-Level Search with Branchless Lower Bound

```cpp
iterator find(const K &key) const {
    for (auto i = min_level; i < used_levels; ++i) {
        if (level(i).empty())
            continue;

        auto first = level(i).begin();
        auto last = level(i).end();
        if (has_pgm(i)) {
            auto range = pgm(i).search(key);
            first = level(i).begin() + range.lo;
            last = level(i).begin() + range.hi;
        }

        auto it = lower_bound_bl(first, last, key);
        if (it != level(i).end() && it->first == key)
            return it->deleted() ? end() : iterator(this, i, it);
    }
    return end();
}
```

The search proceeds from smallest to largest level. This ensures that newer entries (which are in smaller levels) are found first. If a tombstone is found (`it->deleted()`), the search returns `end()` -- the key has been deleted.

The `lower_bound_bl` function is a branchless binary search with prefetching:

```cpp
template<class RandomIt>
static RandomIt lower_bound_bl(RandomIt first, RandomIt last, const K &x) {
    if (first == last)
        return first;
    auto n = std::distance(first, last);
    while (n > 1) {
        auto half = n / 2;
        __builtin_prefetch(&*(first + half / 2), 0, 0);
        __builtin_prefetch(&*(first + half + half / 2), 0, 0);
        first = first[half] < x ? first + half : first;
        n -= half;
    }
    return first + (*first < x);
}
```

The critical line is `first = first[half] < x ? first + half : first`. This uses a conditional move instead of a branch, eliminating branch misprediction penalties. The two `__builtin_prefetch` calls speculatively load the cache lines that the next two iterations will access, hiding memory latency. This is significantly faster than `std::lower_bound` for random access patterns.

#### 3.5 Iterator: Loser Tree for Sorted Traversal

For ordered iteration across all levels, the `DynamicPGMIndex::Iterator` uses a loser tree (tournament tree) to merge the sorted levels:

```cpp
void lazy_initialize() {
    // For each level, position an iterator at the first key > current
    for (uint8_t i = super->min_level; i < super->used_levels; ++i) {
        auto &level = super->level(i);
        if (level.empty()) continue;
        // Use PGM to narrow the search
        auto pos = std::upper_bound(level.begin() + lo, level.begin() + hi,
                                     current.iterator->first);
        if (pos != level.end())
            iterators.emplace_back(i, pos);
    }

    // Build tournament tree over level iterators
    tree = decltype(tree)(iterators.size());
    for (size_t i = 0; i < iterators.size(); ++i)
        tree.insert_start(&iterators[i].iterator->first, i);
    tree.init();
}
```

The lazy initialization is key to performance: the iterator is not fully constructed until the first `++` operation. A simple `find()` that only dereferences the result never pays the cost of building the loser tree.

The `advance()` method extracts the minimum from the tournament tree, handles deduplication (same key in multiple levels), and skips tombstones:

```cpp
void advance() {
    Cursor tmp;
    do {
        tmp = step();  // extract minimum from tournament tree
        // Skip duplicate keys across levels
        while (unconsumed_count > 0 &&
               iterators[tree.min_source()].iterator->first == tmp.iterator->first)
            step();
    } while (unconsumed_count > 0 && tmp.iterator->deleted());
    // ...
}
```

---

### PART 4: COMPARATIVE ANALYSIS -- PGM vs. DA-Tree Per-Node OLS

#### 4.1 The Fundamental Modeling Difference

The PGM-Index and the DA-Tree solve the same problem -- "given a sorted key, predict its position" -- but they approach it from opposite directions.

**PGM approach: Error bound first, segment count follows.**

The algorithm starts with a hard error bound `Epsilon` and asks: "What is the minimum number of linear segments needed so that every key's predicted position is within `Epsilon` of its true position?" The answer is provably optimal -- no algorithm can use fewer segments for the same guarantee. The segment boundaries are placed exactly where the data distribution forces them (where the feasibility cone collapses).

**DA-Tree approach: Node size first, error follows.**

The algorithm starts with a fixed node size `leaf_slots = 64` (or whatever is configured) and asks: "What is the best-fitting linear model for the keys in this node, and how bad is the worst-case error?" The node boundaries are determined by B-tree split/merge logic (which your Contribution 1 improves with distribution-aware splitting), and the OLS model is the L2-optimal fit within each node.

This inversion has deep consequences:

| Property | PGM (error-first) | DA-Tree (size-first) |
|----------|-------------------|---------------------|
| Error guarantee | Hard, by construction | Soft, measured post-hoc |
| Segment/node count | Minimized for given epsilon | Fixed by fan-out choice |
| Adaptivity to data | Segments are longer in linear regions, shorter in irregular regions | All nodes have the same max size regardless of data character |
| Search window | Constant: `[pos-Epsilon, pos+Epsilon+2]` | Variable: depends on `max_error` or histogram bucket |

Consider a region of your 200M wiki timestamps where 100K consecutive keys are perfectly linearly spaced. PGM might cover this entire region with a single segment (100K keys, epsilon still satisfied). The DA-Tree would use ~100K/64 = ~1562 leaf nodes, each with its own model, all with near-zero error. PGM uses 16 bytes for this region; the DA-Tree uses ~1562 * 1130 bytes = ~1.7 MB.

Conversely, in a region with highly irregular spacing (e.g., bursty edits creating clusters), PGM creates many short segments, potentially one per ~epsilon keys. The DA-Tree has the same node size regardless. In this region, PGM and the DA-Tree converge toward similar per-key costs.

#### 4.2 Numerical Precision and Correctness

**PGM's exact arithmetic guarantee:**

The `OptimalPiecewiseLinearModel` class uses `__int128` for all slope comparisons in the segment construction loop. The `Slope` comparison `dy * p.dx < dx * p.dy` is exact when `dy` and `dx` are `__int128`. For `uint64_t` keys and `size_t` ranks, the products are at most 128 bits, which fits exactly in `__int128`. This means the decision of whether a point fits in the current segment is **never wrong due to rounding**.

Float is used only in the final `Segment` struct (4 bytes for the slope). But by that point, the segment boundaries have already been determined exactly, and the float slope just needs to produce predictions within epsilon of the true rank. The algorithm's construction already guarantees this.

**DA-Tree's double-precision OLS:**

```cpp
double sum_x = 0.0, sum_y = 0.0, sum_xy = 0.0, sum_xx = 0.0;
// ...
double denom = dn * sum_xx - sum_x * sum_x;
if (denom == 0.0) { ... }
double slope = (dn * sum_xy - sum_x * sum_y) / denom;
```

The expression `dn * sum_xx - sum_x * sum_x` suffers from catastrophic cancellation when the keys are tightly clustered relative to their magnitude. For wiki timestamps (which are large 64-bit values with small relative differences), the terms `dn * sum_xx` and `sum_x * sum_x` can be astronomically large and nearly equal, causing the difference to lose many significant digits.

Your `key_min` subtraction (`double x = (double)keys[i] - x0`) helps significantly by centering the data, but the fundamental issue remains: `double` has only ~15-16 significant decimal digits, while `uint64_t` timestamps can have 19 digits. After centering, if the key range within a node spans less than ~1000 distinct values (which is common for a 64-slot leaf node covering timestamps differing by microseconds), the OLS computation is fine. But if the node covers a wider range or has uneven spacing, precision degrades.

#### 4.3 Memory Efficiency

For a concrete comparison with 200M `uint64_t` keys:

**PGM-Index (Epsilon=64, EpsilonRecursive=4):**
- Leaf segments: ~200M/64 = ~3.125M segments, each 16 bytes = ~50 MB
- Level 1 segments: ~3.125M/4 = ~781K segments = ~12.5 MB
- Level 2+: geometrically decreasing, total < 5 MB
- **Total index size: ~67 MB** (plus the original 1.6 GB data array, which is NOT stored in the index)
- The index does NOT store the keys or values -- it is a pure position-prediction structure layered on top of the original sorted array.

**DA-Tree (leaf_slots=64, inner_slots=64):**
- Leaf nodes: ~200M/64 = ~3.125M nodes
- Per leaf node: `sizeof(DALeafNode)` base + `64 * 8` (keys) + `64 * 8` (values) + `sizeof(LinearModel)` overhead
- `DALeafNode` struct: 2 (level) + 2 (slotuse) + 1 (use_model) + sizeof(LinearModel) + 2 (modifications) + 1 (stale_error) + pointers + heap-allocated arrays
- `LinearModel`: 8 (slope) + 8 (intercept) + 8 (key_min) + 1 (max_error) + `HistogramErrorBounds` (8 + 8 + 8 = 24 bytes for buckets and range) = ~49 bytes
- Per leaf total: ~49 (model overhead) + 1024 (keys) + 1024 (values) + ~50 (node overhead + pointers) = ~2147 bytes
- Total leaf memory: ~3.125M * 2147 = ~6.7 GB
- But the keys and values are stored in the leaves, so the data itself accounts for ~2048 bytes per leaf.
- **Net index overhead per leaf**: ~99 bytes (model + node metadata + pointers)
- **Total index overhead**: ~3.125M * 99 = ~310 MB
- Inner nodes add additional overhead for the tree structure.

The PGM index is roughly 4.6x smaller in pure index overhead. However, this comparison is slightly misleading because the PGM index requires the original sorted array to exist separately, while the DA-Tree stores the data within its leaves. If you count total memory (data + index), the DA-Tree stores each key once in the leaf, while PGM needs the original array untouched. For a read-only workload where the data array already exists, PGM adds only ~67 MB; the DA-Tree replaces the array with ~6.7 GB of leaf storage plus inner nodes.

#### 4.4 Search Performance

**PGM search path for a single key:**
1. Start at top-level segment (1 segment evaluation)
2. Per internal level: evaluate segment to predict position, linear scan ~10 segments to find correct one
3. Repeat for ~7-8 levels
4. At leaf level: evaluate segment to predict position in data array, binary search within `[pos-64, pos+66]`
5. Total: ~8 segment evaluations + ~8 * 5 comparisons (linear scans) + ~7 comparisons (final binary search) = ~87 operations, all on contiguous memory

**DA-Tree search path for a single key:**
1. At root inner node: model prediction + linear scan within error window, or binary search fallback
2. Follow child pointer (cache miss)
3. Repeat for ~4 inner node levels (tree height with fan-out 64)
4. At leaf node: model prediction + linear/binary scan within error window
5. Total: ~5 model predictions + ~5 * error_window scans + ~5 pointer dereferences

The number of operations is similar, but the memory access pattern is different. PGM's segments are contiguous in a vector, so levels 0-2 of the internal structure are likely in the L2/L3 cache after a few warm-up queries. The DA-Tree's inner nodes are separately allocated and pointer-linked, so each level traversal is a potential cache miss.

Your speculative prefetch (`__builtin_prefetch(inner->childid[predicted], 0, 3)` at line 244 of DATree.cpp) helps mitigate this, but it only covers one level of lookahead. PGM's contiguous layout means the hardware prefetcher handles multiple levels automatically.

#### 4.5 Dynamic Operations: In-Place B-Tree vs. LSM-Tree

**DA-Tree insert:**
```
O(log_64(n)) tree traversal
+ O(64) leaf shift for insertion
+ O(1) or O(64) lazy/full retrain
+ occasional O(64^2) split with distribution-aware split point
```

**DynamicPGMIndex insert:**
```
O(buffer_size) for buffer insertion (fast path)
+ O(sum of merged levels) for cascade merge (amortized rare)
+ O(merged_level_size) for PGM rebuild on target level
```

The DA-Tree has **consistent per-operation latency**: every insert is O(log n) worst case (plus O(n) for a split, but splits are rare). The DynamicPGMIndex has **amortized low cost but high variance**: most inserts go into the buffer in O(1), but the cascade merge can be O(n) when it reaches a large level.

For write-heavy workloads:
- DA-Tree: predictable latency, lazy retraining amortizes model maintenance
- DynamicPGMIndex: high throughput in bursts, but occasional long pauses during merges

For read-heavy workloads after bulk loading:
- DA-Tree: O(log n) with model-guided search at each node
- PGMIndex (static): O(log_EpsilonRecursive(n/Epsilon)) with contiguous memory, no pointer chasing

**Delete semantics are particularly different:**

DA-Tree performs a true in-place delete: the key is removed from the leaf, elements shift left, and the model may be lazily retrained. If the leaf underflows, a borrow or merge with a sibling occurs. The key is gone immediately.

DynamicPGMIndex inserts a tombstone. The key still exists in whatever level it was in, but a tombstone in a smaller level shadows it. The actual removal only happens when the tombstone and the original entry are in the same merge and `SkipDeleted` is true:

```cpp
// merge() with SkipDeleted=true:
} else if (SkipDeleted && first1->deleted()) {
    ++first1;   // tombstone
    ++first2;   // original entry
    // neither is written to output -- both are eliminated
}
```

This means deleted keys continue to consume space until a merge at the appropriate level. Space amplification of up to 2x is possible with heavy delete workloads.

#### 4.6 Your Three Contributions in PGM Context

**Contribution 1 -- Distribution-Aware Splitting:**

Your `find_optimal_split_point()` searches the middle 50% of a node for the position minimizing combined weighted model error:

```cpp
for (int p = lo; p <= hi; p++) {
    uint32_t left_err  = LinearModel::compute_error_for_range(keys, (size_t)p);
    uint32_t right_err = LinearModel::compute_error_for_range(keys + p, (size_t)(n - p));
    double cost = (double)p * (double)left_err + (double)(n - p) * (double)right_err;
    if (cost < best_cost) { best_cost = cost; best_pos = p; }
}
```

PGM does not have "splits" in the traditional sense. Its segments are determined by the data distribution during construction. In effect, PGM's segment boundaries are the "optimal split points" -- they are placed exactly where the data forces a new linear model, and they are provably optimal in the sense that no fewer splits can achieve the same error bound.

Your contribution is valuable because within the B-tree paradigm, the split point is a degree of freedom that the standard midpoint heuristic wastes. However, your O(n^2) split-point search is expensive relative to PGM's O(n) segmentation, which finds all optimal boundaries in a single pass.

**Contribution 2 -- Lazy Retraining:**

Your lazy retraining defers model updates until `stale_max_error > RETRAIN_ERROR_THRESHOLD` or `modifications_since_retrain >= RETRAIN_MOD_THRESHOLD`:

```cpp
bool DATree::lazy_retrain_leaf(DALeafNode* leaf) {
    leaf->modifications_since_retrain++;
    uint8_t estimated_error = leaf->stale_max_error;
    if (estimated_error < 255) estimated_error++;
    leaf->stale_max_error = estimated_error;
    if (estimated_error > RETRAIN_ERROR_THRESHOLD ||
        leaf->modifications_since_retrain >= RETRAIN_MOD_THRESHOLD) {
        retrain_leaf_model(leaf);
        return true;
    }
    return false;
}
```

PGM's dynamic variant does not have this concept because it never modifies models in place. When a level is merged, the PGM index for the target level is rebuilt entirely from scratch:

```cpp
if (has_pgm(target))
    pgm(target) = PGMType(level(target).begin(), level(target).end());
```

This is a "rebuild everything or nothing" approach. It is simpler to reason about correctness (the index is always consistent with the data) but wastes work when only a small fraction of the data has changed.

Your lazy retraining is a meaningful optimization for the B-tree paradigm. The conservative error estimate (incrementing by 1 per modification) is safe because each single insert/delete shifts at most one rank for adjacent keys. However, the RETRAIN_MOD_THRESHOLD of 8 means that after 8 inserts into a 64-slot node, the model is retrained regardless. Since the retrain is O(64), the amortized cost per insert is O(64/8) = O(8), which is modest.

**Contribution 3 -- Histogram Error Bounds:**

Your `HistogramErrorBounds` divides the key range into 8 buckets and tracks per-bucket max error. This lets `model_search()` use a tighter search window for keys in low-error regions:

```cpp
int hist_err = (int)model.error_bounds.get_error_bound(target);
int global_err = std::max((int)model.max_error, 1);
if (hist_err > 0 && hist_err < global_err) {
    err = hist_err + 1;  // tighter window
} else {
    err = global_err;    // fallback to global
}
```

This is conceptually similar to what PGM achieves structurally. PGM's segments are inherently adaptive to local error patterns: a region with low error gets long segments (fewer lookups), while a region with high error gets short segments (more precise predictions). The segment boundaries ARE the "histogram buckets" -- they delineate regions of different error characteristics.

Your histogram approach adds 24 bytes per node (`8 * 1 + 8 + 8` for bucket errors, key_min, key_max) and provides at most an 8x reduction in search window for keys in the lowest-error bucket. PGM achieves this automatically by having variable-length segments, at the cost of 16 bytes per segment but with no per-query overhead to look up the histogram.

The 8-bucket histogram is a good pragmatic choice for the B-tree paradigm. With 64 keys per node, each bucket covers ~8 keys on average, which is fine granularity for error tracking. For nodes where the error is concentrated in one region (e.g., a cluster of close-together keys at one end), the histogram can reduce the search window from the global max_error to near-zero for keys in the other buckets.

#### 4.7 Optimality Guarantees

The PGM paper proves that the shrinking-cone algorithm produces the **minimum number of segments** for a given epsilon. The proof relies on the following argument:

1. The algorithm processes points left to right, maintaining the set of feasible linear functions (the cone).
2. When a new point collapses the cone (no feasible line exists), a new segment MUST start -- this is not a heuristic choice but a necessity.
3. Any algorithm that uses fewer segments would need at least one segment covering the point that collapsed the cone, but no linear function through that region satisfies the epsilon bound -- contradiction.

No analogous optimality guarantee exists for the DA-Tree's per-node OLS. The OLS slope minimizes mean squared error but not max error. Two nodes with identical OLS MSE can have very different max errors. And since the DA-Tree uses `max_error` (not MSE) for search, the OLS objective is misaligned with the operational requirement.

That said, for the small node sizes typical of a B-tree (64 keys), the difference between OLS and the optimal-error-bounded line is usually small. The OLS line is a reasonable approximation, and the `use_model = (max_error <= leaf_slots / 4)` threshold disables the model when it is not useful.

---

### PART 5: SUMMARY OF KEY ARCHITECTURAL DIFFERENCES

| Dimension | PGM-Index | DA-Tree |
|-----------|-----------|---------|
| **Model fitting** | Streaming convex hull, O(n) for all segments, exact integer arithmetic | Per-node OLS regression, O(n) per node, double-precision floating point |
| **Error guarantee** | Hard epsilon by construction | Soft, measured post-hoc, capped at 255 |
| **Structure** | Flat contiguous array of segments, implicit recursive hierarchy | Pointer-linked B-tree with heap-allocated nodes |
| **Segment/node sizing** | Variable: determined by data distribution | Fixed: determined by fan-out parameter |
| **Index memory (200M keys)** | ~67 MB (just segments, data array separate) | ~310 MB overhead (data stored in leaves) |
| **Cache behavior** | Sequential access, hardware prefetcher friendly | Pointer chasing, explicit prefetch hints needed |
| **Dynamic inserts** | LSM-style: buffer + cascade merge + PGM rebuild | B-tree: in-place insert + lazy retrain |
| **Dynamic deletes** | Tombstone insertion, deferred GC during merge | In-place removal + shift + borrow/merge |
| **Write latency** | Amortized low, high variance (merge pauses) | Consistent O(log n) |
| **Read latency (static)** | O(log n / log epsilon) with contiguous memory | O(log_fanout n) with pointer chasing |
| **Numerical precision** | Exact (__int128) for segment decisions, float for final prediction | Double throughout, subject to cancellation |
| **Optimality** | Provably minimum segment count | Heuristic (OLS minimizes wrong objective for max-error search) |
| **Implementation complexity** | ~630 lines across 3 files | ~1200 lines across 3 files (with B-tree mechanics) |
agentId: a78828a (for resuming to continue this agent's work if needed)

---

