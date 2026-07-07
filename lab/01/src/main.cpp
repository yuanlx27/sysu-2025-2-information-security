#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numeric>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kMinVariance = 1.0e-4;

struct Options {
  fs::path out_dir = "lab/01/results";
  std::uint32_t seed = 20260707U;
  int samples = 5000;
  int shadow_models = 64;
};

struct Scenario {
  std::string name;
  double overfit_gap;
  double noise;
  double shadow_bias;
  int shadow_models;
};

struct Sample {
  bool member = false;
  double difficulty = 0.0;
  double target_score = 0.0;
  std::vector<double> shadow_in;
  std::vector<double> shadow_out;
};

struct AttackScores {
  std::vector<double> baseline;
  std::vector<double> lira;
  std::vector<double> smooth_lira;
  std::vector<int> labels;
};

struct Metrics {
  double auc = 0.0;
  double balanced_accuracy = 0.0;
  double tpr_at_1_fpr = 0.0;
  double tpr_at_01_fpr = 0.0;
  double top_k_precision = 0.0;
};

double clamp(double value, double lo, double hi) {
  return std::max(lo, std::min(value, hi));
}

double sigmoid(double x) {
  if (x >= 0.0) {
    const double z = std::exp(-x);
    return 1.0 / (1.0 + z);
  }
  const double z = std::exp(x);
  return z / (1.0 + z);
}

double logit(double p) {
  const double safe = clamp(p, 1.0e-6, 1.0 - 1.0e-6);
  return std::log(safe / (1.0 - safe));
}

double mean(const std::vector<double>& values) {
  if (values.empty()) {
    return 0.0;
  }
  return std::accumulate(values.begin(), values.end(), 0.0) /
         static_cast<double>(values.size());
}

double variance(const std::vector<double>& values, double avg) {
  if (values.size() < 2) {
    return kMinVariance;
  }
  double sum = 0.0;
  for (const double value : values) {
    const double diff = value - avg;
    sum += diff * diff;
  }
  return std::max(kMinVariance, sum / static_cast<double>(values.size() - 1));
}

double log_normal_pdf(double x, double mu, double var) {
  const double safe_var = std::max(kMinVariance, var);
  const double diff = x - mu;
  return -0.5 * (std::log(2.0 * kPi * safe_var) + diff * diff / safe_var);
}

double parse_double_arg(const std::string& value, const std::string& name) {
  try {
    std::size_t pos = 0;
    const double parsed = std::stod(value, &pos);
    if (pos != value.size()) {
      throw std::invalid_argument("trailing characters");
    }
    return parsed;
  } catch (const std::exception&) {
    throw std::runtime_error("invalid value for " + name + ": " + value);
  }
}

int parse_int_arg(const std::string& value, const std::string& name) {
  const double parsed = parse_double_arg(value, name);
  if (parsed < 1.0 || std::floor(parsed) != parsed) {
    throw std::runtime_error("invalid positive integer for " + name + ": " + value);
  }
  return static_cast<int>(parsed);
}

Options parse_args(int argc, char** argv) {
  Options options;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    auto require_value = [&](const std::string& name) -> std::string {
      if (i + 1 >= argc) {
        throw std::runtime_error("missing value after " + name);
      }
      return argv[++i];
    };

    if (arg == "--out") {
      options.out_dir = require_value(arg);
    } else if (arg == "--seed") {
      options.seed = static_cast<std::uint32_t>(
          parse_int_arg(require_value(arg), arg));
    } else if (arg == "--samples") {
      options.samples = parse_int_arg(require_value(arg), arg);
    } else if (arg == "--shadow-models") {
      options.shadow_models = parse_int_arg(require_value(arg), arg);
    } else if (arg == "--help" || arg == "-h") {
      std::cout
          << "Usage: mia_lira [--out DIR] [--seed N] [--samples N] "
             "[--shadow-models N]\n";
      std::exit(0);
    } else {
      throw std::runtime_error("unknown argument: " + arg);
    }
  }
  return options;
}

std::vector<Sample> simulate_dataset(const Scenario& scenario,
                                     int sample_count,
                                     std::mt19937& rng) {
  std::normal_distribution<double> normal(0.0, 1.0);
  std::bernoulli_distribution member_coin(0.5);
  std::vector<Sample> samples;
  samples.reserve(static_cast<std::size_t>(sample_count));

  for (int i = 0; i < sample_count; ++i) {
    Sample sample;
    sample.member = member_coin(rng);
    sample.difficulty = normal(rng);

    const double base_logit = 1.00 - 0.90 * sample.difficulty;
    const double member_shift = sample.member ? scenario.overfit_gap : 0.0;
    const double target_noise = scenario.noise * normal(rng);
    sample.target_score = clamp(
        sigmoid(base_logit + member_shift + target_noise), 1.0e-6, 1.0 - 1.0e-6);

    sample.shadow_in.reserve(static_cast<std::size_t>(scenario.shadow_models));
    sample.shadow_out.reserve(static_cast<std::size_t>(scenario.shadow_models));
    for (int j = 0; j < scenario.shadow_models; ++j) {
      const double model_noise = 0.10 * normal(rng);
      const double in_noise = scenario.noise * normal(rng);
      const double out_noise = scenario.noise * normal(rng);
      const double in_score = sigmoid(base_logit + scenario.overfit_gap +
                                      scenario.shadow_bias + model_noise +
                                      in_noise);
      const double out_score = sigmoid(base_logit + scenario.shadow_bias +
                                       model_noise + out_noise);
      sample.shadow_in.push_back(clamp(in_score, 1.0e-6, 1.0 - 1.0e-6));
      sample.shadow_out.push_back(clamp(out_score, 1.0e-6, 1.0 - 1.0e-6));
    }
    samples.push_back(std::move(sample));
  }
  return samples;
}

AttackScores score_attacks(const std::vector<Sample>& samples) {
  AttackScores scores;
  scores.baseline.reserve(samples.size());
  scores.lira.reserve(samples.size());
  scores.smooth_lira.reserve(samples.size());
  scores.labels.reserve(samples.size());

  std::vector<double> all_logit_variances;
  all_logit_variances.reserve(samples.size() * 2);
  for (const Sample& sample : samples) {
    std::vector<double> in_logits;
    std::vector<double> out_logits;
    in_logits.reserve(sample.shadow_in.size());
    out_logits.reserve(sample.shadow_out.size());
    for (const double value : sample.shadow_in) {
      in_logits.push_back(logit(value));
    }
    for (const double value : sample.shadow_out) {
      out_logits.push_back(logit(value));
    }
    const double in_mu = mean(in_logits);
    const double out_mu = mean(out_logits);
    all_logit_variances.push_back(variance(in_logits, in_mu));
    all_logit_variances.push_back(variance(out_logits, out_mu));
  }
  const double logit_prior_variance =
      std::max(kMinVariance, mean(all_logit_variances));

  for (const Sample& sample : samples) {
    const double in_mu = mean(sample.shadow_in);
    const double out_mu = mean(sample.shadow_out);
    const double in_var = variance(sample.shadow_in, in_mu);
    const double out_var = variance(sample.shadow_out, out_mu);
    const double n = static_cast<double>(sample.shadow_in.size());

    // Baseline: a global confidence threshold attack.
    scores.baseline.push_back(sample.target_score);

    // LiRA: sample-wise likelihood ratio under in/out shadow distributions.
    const double lira =
        log_normal_pdf(sample.target_score, in_mu, in_var) -
        log_normal_pdf(sample.target_score, out_mu, out_var);
    scores.lira.push_back(lira);

    // Improvement: model probabilities in logit space and shrink noisy
    // variances toward a global prior. The simulation noise is added before
    // sigmoid, so this is a better matched Gaussian approximation.
    std::vector<double> in_logits;
    std::vector<double> out_logits;
    in_logits.reserve(sample.shadow_in.size());
    out_logits.reserve(sample.shadow_out.size());
    for (const double value : sample.shadow_in) {
      in_logits.push_back(logit(value));
    }
    for (const double value : sample.shadow_out) {
      out_logits.push_back(logit(value));
    }
    const double logit_in_mu = mean(in_logits);
    const double logit_out_mu = mean(out_logits);
    const double logit_in_var = variance(in_logits, logit_in_mu);
    const double logit_out_var = variance(out_logits, logit_out_mu);
    const double lambda = 10.0 / (n + 10.0);
    const double smooth_in_var =
        (1.0 - lambda) * logit_in_var + lambda * logit_prior_variance;
    const double smooth_out_var =
        (1.0 - lambda) * logit_out_var + lambda * logit_prior_variance;
    const double target_logit = logit(sample.target_score);
    const double smooth =
        log_normal_pdf(target_logit, logit_in_mu, smooth_in_var) -
        log_normal_pdf(target_logit, logit_out_mu, smooth_out_var);
    scores.smooth_lira.push_back(smooth);

    scores.labels.push_back(sample.member ? 1 : 0);
  }
  return scores;
}

Metrics evaluate(const std::vector<double>& raw_scores,
                 const std::vector<int>& labels) {
  if (raw_scores.size() != labels.size() || raw_scores.empty()) {
    throw std::runtime_error("invalid score/label vectors");
  }

  struct Item {
    double score;
    int label;
  };
  std::vector<Item> items;
  items.reserve(raw_scores.size());
  int positives = 0;
  for (std::size_t i = 0; i < raw_scores.size(); ++i) {
    items.push_back({raw_scores[i], labels[i]});
    positives += labels[i] == 1 ? 1 : 0;
  }
  const int negatives = static_cast<int>(items.size()) - positives;
  if (positives == 0 || negatives == 0) {
    throw std::runtime_error("labels must contain both classes");
  }

  std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
    if (a.score == b.score) {
      return a.label > b.label;
    }
    return a.score > b.score;
  });

  double rank_sum_pos = 0.0;
  for (std::size_t i = 0; i < items.size(); ++i) {
    if (items[i].label == 1) {
      rank_sum_pos += static_cast<double>(items.size() - i);
    }
  }
  Metrics metrics;
  metrics.auc = (rank_sum_pos -
                 static_cast<double>(positives) * (positives + 1) / 2.0) /
                (static_cast<double>(positives) * negatives);

  int tp = 0;
  int fp = 0;
  double best_balanced = 0.0;
  double best_tpr_1 = 0.0;
  double best_tpr_01 = 0.0;
  for (const Item& item : items) {
    if (item.label == 1) {
      ++tp;
    } else {
      ++fp;
    }
    const double tpr = static_cast<double>(tp) / positives;
    const double fpr = static_cast<double>(fp) / negatives;
    const double tnr = 1.0 - fpr;
    best_balanced = std::max(best_balanced, 0.5 * (tpr + tnr));
    if (fpr <= 0.01 + 1.0e-12) {
      best_tpr_1 = std::max(best_tpr_1, tpr);
    }
    if (fpr <= 0.001 + 1.0e-12) {
      best_tpr_01 = std::max(best_tpr_01, tpr);
    }
  }
  metrics.balanced_accuracy = best_balanced;
  metrics.tpr_at_1_fpr = best_tpr_1;
  metrics.tpr_at_01_fpr = best_tpr_01;

  const std::size_t k = std::min<std::size_t>(100, items.size());
  int top_tp = 0;
  for (std::size_t i = 0; i < k; ++i) {
    top_tp += items[i].label == 1 ? 1 : 0;
  }
  metrics.top_k_precision = static_cast<double>(top_tp) / static_cast<double>(k);
  return metrics;
}

void write_header(std::ofstream& out) {
  out << "scenario,method,samples,shadow_models,overfit_gap,noise,auc,"
         "balanced_accuracy,tpr_at_1_fpr,tpr_at_0_1_fpr,top_100_precision\n";
}

void write_row(std::ofstream& out,
               const Scenario& scenario,
               const std::string& method,
               int sample_count,
               const Metrics& metrics) {
  out << scenario.name << ',' << method << ',' << sample_count << ','
      << scenario.shadow_models << ',' << scenario.overfit_gap << ','
      << scenario.noise << ',' << metrics.auc << ','
      << metrics.balanced_accuracy << ',' << metrics.tpr_at_1_fpr << ','
      << metrics.tpr_at_01_fpr << ',' << metrics.top_k_precision << '\n';
}

void run_scenario(const Scenario& scenario,
                  int sample_count,
                  std::mt19937& rng,
                  std::ofstream& csv,
                  std::ostream& log) {
  const auto samples = simulate_dataset(scenario, sample_count, rng);
  const auto scores = score_attacks(samples);
  const Metrics baseline = evaluate(scores.baseline, scores.labels);
  const Metrics lira = evaluate(scores.lira, scores.labels);
  const Metrics smooth = evaluate(scores.smooth_lira, scores.labels);

  write_row(csv, scenario, "baseline-threshold", sample_count, baseline);
  write_row(csv, scenario, "lira-gaussian", sample_count, lira);
  write_row(csv, scenario, "variance-smoothed-lira", sample_count, smooth);

  log << std::fixed << std::setprecision(4)
      << "scenario=" << scenario.name
      << " shadows=" << scenario.shadow_models
      << " gap=" << scenario.overfit_gap
      << " noise=" << scenario.noise << '\n'
      << "  baseline: AUC=" << baseline.auc
      << " BA=" << baseline.balanced_accuracy
      << " TPR@0.1%FPR=" << baseline.tpr_at_01_fpr << '\n'
      << "  LiRA:     AUC=" << lira.auc
      << " BA=" << lira.balanced_accuracy
      << " TPR@0.1%FPR=" << lira.tpr_at_01_fpr << '\n'
      << "  smooth:   AUC=" << smooth.auc
      << " BA=" << smooth.balanced_accuracy
      << " TPR@0.1%FPR=" << smooth.tpr_at_01_fpr << "\n\n";
}

std::vector<Scenario> default_scenarios(int shadow_models) {
  return {
      {"default", 0.95, 0.42, 0.00, shadow_models},
      {"low-overfit", 0.55, 0.44, 0.00, shadow_models},
      {"medium-overfit", 0.85, 0.42, 0.00, shadow_models},
      {"high-overfit", 1.15, 0.40, 0.00, shadow_models},
      {"shadow-8", 0.95, 0.42, 0.00, 8},
      {"shadow-16", 0.95, 0.42, 0.00, 16},
      {"shadow-32", 0.95, 0.42, 0.00, 32},
      {"shadow-64", 0.95, 0.42, 0.00, 64},
  };
}

}  // namespace

int main(int argc, char** argv) {
  try {
    const Options options = parse_args(argc, argv);
    fs::create_directories(options.out_dir);

    std::mt19937 rng(options.seed);
    const fs::path csv_path = options.out_dir / "metrics.csv";
    const fs::path log_path = options.out_dir / "run.log";
    std::ofstream csv(csv_path);
    std::ofstream log_file(log_path);
    if (!csv) {
      throw std::runtime_error("cannot open " + csv_path.string());
    }
    if (!log_file) {
      throw std::runtime_error("cannot open " + log_path.string());
    }

    std::ostringstream log;
    log << "LiRA membership inference simulation\n"
        << "seed=" << options.seed
        << " samples=" << options.samples
        << " default_shadow_models=" << options.shadow_models << "\n\n";
    write_header(csv);
    for (const Scenario& scenario : default_scenarios(options.shadow_models)) {
      run_scenario(scenario, options.samples, rng, csv, log);
    }

    log_file << log.str();
    std::cout << log.str();
    std::cout << "wrote " << csv_path << '\n'
              << "wrote " << log_path << '\n';
  } catch (const std::exception& error) {
    std::cerr << "error: " << error.what() << '\n';
    return 1;
  }
  return 0;
}
