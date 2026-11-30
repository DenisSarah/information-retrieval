#include "rank.hpp"
#include "blocks.hpp"
#include "search/text.hpp"

#include <algorithm>
#include <cmath>
#include <queue>
#include <stdexcept>
#include <tuple>
#include <unordered_map>

namespace l1 {
namespace {
struct List {
    std::vector<Block> blocks;
    std::vector<Posting> docs;
    std::vector<std::vector<uint32_t>> positions;

    void open(Segment& index, Term entry) {
        blocks = l1::blocks(index, entry);
        docs.clear();
        docs.reserve(entry.df);
        for (const auto& block : blocks)
            read_docs(index, block, docs);
        positions.clear();
        positions.resize(blocks.size());
    }

    const std::vector<uint32_t>& coordinates(Segment& index, size_t posting) {
        size_t b = posting / block_docs;
        if (positions[b].empty())
            positions[b] = read_positions(index, blocks[b], docs.data() + b * block_docs);
        return positions[b];
    }
};

void proximity(Segment& index, List& a, List& b, double idf, std::vector<double>& bonus) {
    size_t i = 0, j = 0;
    while (i < a.docs.size() && j < b.docs.size()) {
        auto x = a.docs[i], y = b.docs[j];
        if (x.doc < y.doc) {
            ++i;
            continue;
        }
        if (y.doc < x.doc) {
            ++j;
            continue;
        }
        const auto& left_positions = a.coordinates(index, i);
        const auto& right_positions = b.coordinates(index, j);
        unsigned best = UINT32_MAX;
        unsigned l = x.begin, r = y.begin;
        while (l < x.end && r < y.end) {
            auto left = left_positions[l], right = right_positions[r];
            if (right <= left) {
                ++r;
                continue;
            }
            best = std::min(best, right - left);
            if (best == 1)
                break;
            ++l;
        }
        if (best != UINT32_MAX)
            bonus[x.doc] += idf / best;
        ++i;
        ++j;
    }
}

struct Candidate {
    double score;
    uint32_t doc;
};
struct Better {
    bool operator()(Candidate a, Candidate b) const {
        return a.score != b.score ? a.score > b.score : a.doc < b.doc;
    }
};
using Top = std::priority_queue<Candidate, std::vector<Candidate>, Better>;

struct Word {
    uint64_t df = 0;
    double idf = 0;
    List list;
    std::vector<Term> segments;
};

struct Plan {
    std::vector<Word*> sequence, distinct;
    std::vector<Top> heaps;
    uint64_t total = 0;

    void score(Segment& index, unsigned first, const std::vector<double>& norm, size_t k,
               const std::vector<double>& weights, double k1, size_t model) {
        std::vector<double> base(norm.size()), bonus(norm.size());
        for (auto word : distinct) {
            for (auto p : word->list.docs) {
                double tf = p.end - p.begin;
                base[p.doc] += word->idf * (tf * (k1 + 1)) / (tf + norm[p.doc]);
            }
        }
        if (std::any_of(weights.begin(), weights.end(), [](double w) { return w > 0; })) {
            for (size_t i = 1; i < sequence.size(); ++i) {
                auto a = sequence[i - 1], b = sequence[i];
                proximity(index, a->list, b->list, std::min(a->idf, b->idf), bonus);
            }
        }
        for (unsigned d = 0; d < base.size(); ++d) {
            if (!base[d])
                continue;
            if (model == 0)
                ++total;
            for (size_t w = 0; w < weights.size(); ++w) {
                Candidate hit{base[d] + weights[w] * bonus[d], first + d};
                auto& heap = heaps[model * weights.size() + w];
                if (heap.size() == k) {
                    if (!Better{}(hit, heap.top()))
                        continue;
                    heap.pop();
                }
                heap.push(hit);
            }
        }
    }
};
}

std::vector<QueryResult> search_batch(const std::filesystem::path& dir,
                                      const std::vector<Query>& queries, size_t k,
                                      const std::vector<double>& weights,
                                      const std::vector<BM25>& models) {
    const auto info = read_info(dir);
    const auto segments = info.segments();
    const auto [docs, tokens] = info;
    std::unordered_map<std::string, Word> words;
    std::vector<Plan> plans(queries.size());
    for (size_t q = 0; q < queries.size(); ++q) {
        auto& plan = plans[q];
        for (const auto& token : search::tokenize(queries[q].text)) {
            auto* w = &words[token];
            plan.sequence.push_back(w);
            if (std::find(plan.distinct.begin(), plan.distinct.end(), w) == plan.distinct.end())
                plan.distinct.push_back(w);
        }
        plan.heaps.resize(models.size() * weights.size());
    }
    for (unsigned s = 0; s < segments && !words.empty(); ++s) {
        Segment index(segment(dir, s), info.count_in(s));
        for (auto& [term, w] : words) {
            auto entry = index.find(term);
            w.df += entry.df;
            w.segments.push_back(entry);
        }
    }
    for (auto& item : words) {
        auto& w = item.second;
        if (w.df > docs)
            throw std::runtime_error("Некорректная частота документа");
        w.idf = std::log1p((docs - w.df + 0.5) / (w.df + 0.5));
    }
    for (unsigned s = 0; s < segments && tokens && !words.empty(); ++s) {
        unsigned first = s * segment_docs;
        unsigned count = info.count_in(s);
        Segment index(segment(dir, s), count);
        bool any = false;
        for (auto& item : words) {
            auto& w = item.second;
            auto entry = w.segments[s];
            w.list.open(index, entry);
            any |= entry.df != 0;
        }
        if (!any)
            continue;
        std::vector<double> norm;
        norm.reserve(count);
        for (size_t m = 0; m < models.size(); ++m) {
            auto [k1, b] = models[m];
            norm.clear();
            for (double length : index.lengths)
                norm.push_back(k1 * (1 - b + b * length * docs / tokens));
            for (auto& plan : plans)
                plan.score(index, first, norm, k, weights, k1, m);
        }
    }
    std::vector<QueryResult> result(queries.size());
    std::vector<std::vector<Hit*>> pending(segments);
    for (size_t q = 0; q < plans.size(); ++q) {
        result[q].total = plans[q].total;
        result[q].rankings.resize(plans[q].heaps.size());
        for (size_t w = 0; w < plans[q].heaps.size(); ++w) {
            auto& heap = plans[q].heaps[w];
            auto& hits = result[q].rankings[w];
            hits.resize(heap.size());
            for (auto it = hits.rbegin(); it != hits.rend(); ++it) {
                auto hit = heap.top();
                heap.pop();
                *it = {hit.doc, hit.score, {}, {}};
                pending[hit.doc / segment_docs].push_back(&*it);
            }
        }
    }
    for (unsigned s = 0; s < segments; ++s) {
        if (pending[s].empty())
            continue;
        Segment index(segment(dir, s), info.count_in(s));
        for (Hit* hit : pending[s])
            std::tie(hit->external, hit->title) = index.document(hit->doc % segment_docs);
    }
    return result;
}
}
