//! TASK-17: External Independent RT Conformance Adapter (read-only against rust-tsume).
//! Calls `rust_tsume::proof::verify_proof_dag_strict` directly without modifying RT.
//! Exit codes: 0 = VALID, 1 = INVALID, 2 = UNKNOWN / INCOMPARABLE.

use rust_tsume::{
    board::{Board, Move},
    control::Control,
    piece::Color,
    proof::{verify_proof_dag_strict, ProofDag, ProofDagNode, ProofId},
};
use std::io::{self, BufRead};

fn main() {
    let stdin = io::stdin();
    let mut lines = stdin.lock().lines();

    let sfen = match lines.next() {
        Some(Ok(l)) => l.trim().to_string(),
        _ => {
            println!("{{\"verdict\":\"INVALID\",\"reason\":\"missing_sfen\"}}");
            std::process::exit(1);
        }
    };

    let meta = match lines.next() {
        Some(Ok(l)) => l,
        _ => {
            println!("{{\"verdict\":\"INVALID\",\"reason\":\"missing_meta\"}}");
            std::process::exit(1);
        }
    };
    let parts: Vec<&str> = meta.split_whitespace().collect();
    if parts.len() != 4 {
        println!("{{\"verdict\":\"INVALID\",\"reason\":\"malformed_meta\"}}");
        std::process::exit(1);
    }

    let attacker = match parts[0] {
        "black" => Color::Black,
        "white" => Color::White,
        _ => {
            println!("{{\"verdict\":\"INVALID\",\"reason\":\"invalid_attacker\"}}");
            std::process::exit(1);
        }
    };
    let bound_plies: Option<usize> = if parts[1] == "none" {
        None
    } else {
        match parts[1].parse::<usize>() {
            Ok(v) => Some(v),
            Err(_) => {
                println!("{{\"verdict\":\"INVALID\",\"reason\":\"invalid_bound_plies\"}}");
                std::process::exit(1);
            }
        }
    };
    let root_id: u32 = match parts[2].parse() {
        Ok(v) => v,
        Err(_) => {
            println!("{{\"verdict\":\"INVALID\",\"reason\":\"invalid_root_id\"}}");
            std::process::exit(1);
        }
    };
    let num_nodes: usize = match parts[3].parse() {
        Ok(v) => v,
        Err(_) => {
            println!("{{\"verdict\":\"INVALID\",\"reason\":\"invalid_num_nodes\"}}");
            std::process::exit(1);
        }
    };

    let board = match Board::from_sfen(&sfen) {
        Ok(b) => b,
        Err(e) => {
            println!("{{\"verdict\":\"INVALID\",\"reason\":\"sfen_parse_error\",\"detail\":\"{}\"}}", e.replace('"', "'"));
            std::process::exit(1);
        }
    };

    let mut nodes: Vec<ProofDagNode> = Vec::with_capacity(num_nodes);
    for expected_idx in 0..num_nodes {
        let line = match lines.next() {
            Some(Ok(l)) => l,
            _ => {
                println!("{{\"verdict\":\"INVALID\",\"reason\":\"truncated_nodes\"}}");
                std::process::exit(1);
            }
        };
        let toks: Vec<&str> = line.split_whitespace().collect();
        if toks.len() < 3 {
            println!("{{\"verdict\":\"INVALID\",\"reason\":\"malformed_node_line\"}}");
            std::process::exit(1);
        }
        let nid: usize = match toks[0].parse() {
            Ok(v) => v,
            Err(_) => {
                println!("{{\"verdict\":\"INVALID\",\"reason\":\"invalid_node_id\"}}");
                std::process::exit(1);
            }
        };
        if nid != expected_idx {
            println!("{{\"verdict\":\"INVALID\",\"reason\":\"non_canonical_node_id\"}}");
            std::process::exit(1);
        }
        let kind = toks[1];
        let edge_cnt: usize = match toks[2].parse() {
            Ok(v) => v,
            Err(_) => {
                println!("{{\"verdict\":\"INVALID\",\"reason\":\"invalid_edge_count\"}}");
                std::process::exit(1);
            }
        };
        if toks.len() != 3 + edge_cnt * 2 {
            println!("{{\"verdict\":\"INVALID\",\"reason\":\"edge_token_count_mismatch\"}}");
            std::process::exit(1);
        }

        let node = match kind {
            "mated" => {
                if edge_cnt != 0 {
                    println!("{{\"verdict\":\"INVALID\",\"reason\":\"mated_with_edges\"}}");
                    std::process::exit(1);
                }
                ProofDagNode::Mated
            }
            "attack_or" => {
                if edge_cnt != 1 {
                    println!("{{\"verdict\":\"INVALID\",\"reason\":\"attack_or_edge_count\"}}");
                    std::process::exit(1);
                }
                let mv = match Move::from_usi(toks[3]) {
                    Some(m) => m,
                    None => {
                        println!("{{\"verdict\":\"INVALID\",\"reason\":\"illegal_usi_move\"}}");
                        std::process::exit(1);
                    }
                };
                let ch: u32 = match toks[4].parse() {
                    Ok(v) => v,
                    Err(_) => {
                        println!("{{\"verdict\":\"INVALID\",\"reason\":\"invalid_child_id\"}}");
                        std::process::exit(1);
                    }
                };
                ProofDagNode::Attack { mv, child: ProofId(ch) }
            }
            "defend_and" => {
                let mut replies = Vec::with_capacity(edge_cnt);
                for i in 0..edge_cnt {
                    let mv = match Move::from_usi(toks[3 + i * 2]) {
                        Some(m) => m,
                        None => {
                            println!("{{\"verdict\":\"INVALID\",\"reason\":\"illegal_usi_move\"}}");
                            std::process::exit(1);
                        }
                    };
                    let ch: u32 = match toks[4 + i * 2].parse() {
                        Ok(v) => v,
                        Err(_) => {
                            println!("{{\"verdict\":\"INVALID\",\"reason\":\"invalid_child_id\"}}");
                            std::process::exit(1);
                        }
                    };
                    replies.push((mv, ProofId(ch)));
                }
                ProofDagNode::Defend { replies }
            }
            _ => {
                println!("{{\"verdict\":\"INVALID\",\"reason\":\"forbidden_node_kind\"}}");
                std::process::exit(1);
            }
        };
        nodes.push(node);
    }

    let dag = ProofDag {
        nodes,
        root: ProofId(root_id),
    };

    let mut ctl = Control::unlimited();
    match verify_proof_dag_strict(&board, &dag, attacker, &mut ctl) {
        Ok(Some(vp)) => {
            if let Some(u) = bound_plies {
                if vp.upper_bound > u {
                    println!(
                        "{{\"verdict\":\"INVALID\",\"reason\":\"bound_violation\",\"verified_ub\":{},\"bound_plies\":{}}}",
                        vp.upper_bound, u
                    );
                    std::process::exit(1);
                }
            }
            println!(
                "{{\"verdict\":\"VALID\",\"verified_ub\":{},\"visited_nodes\":{}}}",
                vp.upper_bound, vp.visited_nodes
            );
            std::process::exit(0);
        }
        Ok(None) => {
            println!("{{\"verdict\":\"INVALID\",\"reason\":\"rt_verify_proof_dag_strict_rejected\"}}");
            std::process::exit(1);
        }
        Err(reason) => {
            println!(
                "{{\"verdict\":\"UNKNOWN\",\"reason\":\"rt_control_stopped:{:?}\"}}",
                reason
            );
            std::process::exit(2);
        }
    }
}
