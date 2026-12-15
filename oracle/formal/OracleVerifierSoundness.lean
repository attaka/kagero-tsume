/-
  TASK-18 / TASK-25: Formal Verification of Independent Oracle Certificate Verifiers (Lean 4)

  Repository: kagero-tsume-oracle (GMN-02 independent reference oracle track)
  Toolchain : leanprover/lean4:v4.36.0 (pure Lean 4 core, zero `sorry`, zero `admit`, zero custom axioms)

  Scope (Abstract Soundness Theorems corresponding to Python verifiers & GMN-01 TASK-46..50):
    1. Shortest-Mate Dual-Certificate Soundness (`cert_checker.py`, TASK-14):
       - Parity-aware `h - 2` dual refutation for both OR-root (odd `h >= 3`) and
         AND-root (even `h >= 2`), plus general `h - 1` dual soundness.
    2. Positional No-Mate Soundness & Tree-to-Positional Collapse Lemma
       (`nomate_normalizer.py`, TASK-08 / TASK-18):
       - A closed positional no-mate witness implies unbounded no-mate (`∀ d, ¬ WinWithin`).
       - Any finite ancestor-closed history-aware no-mate proof tree collapses into a
         valid positional no-mate certificate preserving unbounded no-mate.
    3. Acyclic DAG Mate Verification Soundness (`kagero_dag_verifier.py`, Stage 2B/2C):
       - Well-founded / rank-decreasing DAG mate certificates imply forced mate within
         the root rank bound, precluding circular justification.
    4. Abstract Hand-Monotone `inferior_hand` Root Soundness (TASK-15 / TASK-24):
       - Under a 1-step hand-monotonicity preorder `≼`, winning within `d` plies is
         upward-closed (`p ≼ q → WinWithin t p d → WinWithin t q d`).
       - At an empty-history root, any shortest winning proof avoids passing through an
         inferior-hand state `q ≼ p`.
    5. Stage 2D Finite Lower-Bound DAG Soundness & SatBound Option 1 (`stage2d_lb_verifier.py`, TASK-21):
       - A valid `DagLowerBoundCert` (all legal OR checks covered, valid AND refutation choice,
         `bound_exhausted` at `rem = 0` requiring `¬IsMated` per SatBound Option 1) proves
         `¬ WinWithin G (turn v) (state v) (rem v)`.
       - SatBound Option 1 formally precludes accepting `bound_exhausted` on a mated AND node.
    6. Stage 2D UB + LB Composition & Contract-Matching Soundness (`stage2d_lb_verifier.py`, TASK-21):
       - Combining a valid `DagMateCert` (`ub`) and `DagLowerBoundCert` (`lb`) on the SAME
         contract `(G, t, s)` with parity-aware `lb ≥ ub - 2` (or `lb ≥ ub - 1`) proves exact
         shortest mate `ub`.
       - Contradictory `ub ≤ lb` on the same contract is logically impossible (`False`).
    7. Mudaai Sequential Safe Reduction & Maximal-vs-Greatest Non-Confluence
       (`mudaai_sakui_oracle.py`, TASK-22 / GMN-01 TASK-46..48):
       - Sequential safe reduction preserves `WinWithin` at every depth `d`.
       - Concrete 2-evasion counterexample formally proving that Maximal Safe Reductions
         need not be unique (non-confluent) and a Greatest Safe Reduction may not exist.
    8. Sakui Set Certification & Grade A vs Grade B Strict Separation
       (`mudaai_sakui_oracle.py`, TASK-22 / GMN-01 TASK-49..50):
       - Formalizes `GradeACookFree` (root-move uniqueness) vs `GradeBCookFree` (recursive
         variation-cook freedom across all defender responses).
       - Proves `GradeBCookFree → GradeACookFree` and constructs a concrete finite game
         proving `¬(GradeACookFree → GradeBCookFree)`.

  IMPORTANT TCB BOUNDARY NOTICE:
    These theorems verify the *abstract proof-checking logic* over a parameterized
    2-player game `Game S`. They do NOT verify the concrete Python/C++ 9x9 Shogi move
    generator, SFEN parser, or JSON parser (those remain in the TCB and are covered
    by independent differential, mutation, and adversarial testing).
-/

namespace OracleVerifierSoundness

/-- Turn indicator in the 2-player tsume-shogi AND/OR game. -/
inductive Turn where
  | OR  : Turn   -- Attacker (Sente / Black): must find at least one checking move
  | AND : Turn   -- Defender (Gote / White): must cover all legal evasions
  deriving DecidableEq, Repr

/-- Flip turn between attacker (OR) and defender (AND). -/
def Turn.flip : Turn → Turn
  | .OR  => .AND
  | .AND => .OR

theorem Turn.flip_flip (t : Turn) : t.flip.flip = t := by
  cases t <;> rfl

/-- Abstract 2-player alternating tsume-shogi game over state type `S`. -/
structure Game (S : Type) where
  orStep  : S → S → Prop   -- Legal attacker checking move
  andStep : S → S → Prop   -- Legal defender evasion move

/--
  `WinWithin G t s d`: Attacker has a forced mate from `(t, s)` within at most `d` plies.
-/
inductive WinWithin {S : Type} (G : Game S) : Turn → S → Nat → Prop where
  | mated {s d} :
      (∀ s', ¬ G.andStep s s') →
      WinWithin G .AND s d
  | orMove {s s' d} :
      G.orStep s s' →
      WinWithin G .AND s' d →
      WinWithin G .OR s (d + 1)
  | andAll {s d} :
      (∀ s', G.andStep s s' → WinWithin G .OR s' d) →
      WinWithin G .AND s (d + 1)

/-- Monotonicity of `WinWithin` in the ply budget `d`. -/
theorem winWithin_mono {S : Type} {G : Game S} {t : Turn} {s : S} {d₁ d₂ : Nat}
    (hwin : WinWithin G t s d₁) (hle : d₁ ≤ d₂) : WinWithin G t s d₂ := by
  induction hwin generalizing d₂ with
  | mated hno =>
      exact WinWithin.mated hno
  | orMove hstep _ ih =>
      cases d₂ with
      | zero => exact False.elim (Nat.not_succ_le_zero _ hle)
      | succ d₂' =>
          exact WinWithin.orMove hstep (ih (Nat.le_of_succ_le_succ hle))
  | andAll _ ih =>
      cases d₂ with
      | zero => exact False.elim (Nat.not_succ_le_zero _ hle)
      | succ d₂' =>
          exact WinWithin.andAll (fun s' hs' => ih s' hs' (Nat.le_of_succ_le_succ hle))

/-!
  ==============================================================================
  SECTION 1: Shortest-Mate Dual-Certificate Soundness (TASK-14 / cert_checker.py)
  ==============================================================================
-/

/-- Every `WinWithin G t s d` has a matching exact ply `k ≤ d` with strict parity:
    OR-root wins always have ODD exact ply, AND-root wins always have EVEN exact ply. -/
theorem winWithin_implies_parity_bound {S : Type} {G : Game S} :
    ∀ {t : Turn} {s : S} {d : Nat},
      WinWithin G t s d →
      ∃ k ≤ d, WinWithin G t s k ∧
        match t with
        | .OR  => k % 2 = 1
        | .AND => k % 2 = 0 := by
  intro t s d hwin
  induction hwin with
  | mated hno =>
      exact ⟨0, Nat.zero_le _, WinWithin.mated hno, by decide⟩
  | @orMove s s' d hstep _ ih =>
      rcases ih with ⟨k, hkle, hkwin, hkeven⟩
      refine ⟨k + 1, Nat.succ_le_succ hkle, WinWithin.orMove hstep hkwin, ?_⟩
      omega
  | @andAll s d _ ih =>
      by_cases h_even : d % 2 = 0
      · cases d with
        | zero =>
            have hno : ∀ s', ¬ G.andStep s s' := by
              intro s' hs'
              rcases ih s' hs' with ⟨k', hk'le, _, hk'odd⟩
              omega
            exact ⟨0, Nat.zero_le _, WinWithin.mated hno, by decide⟩
        | succ d' =>
            have hall : ∀ s', G.andStep s s' → WinWithin G .OR s' d' := by
              intro s' hs'
              rcases ih s' hs' with ⟨k', hk'le, hk'win, hk'odd⟩
              have hk'lt : k' ≤ d' := by omega
              exact winWithin_mono hk'win hk'lt
            refine ⟨d' + 1, Nat.le_succ _, WinWithin.andAll hall, ?_⟩
            omega
      · have hall : ∀ s', G.andStep s s' → WinWithin G .OR s' d := by
          intro s' hs'
          rcases ih s' hs' with ⟨k', hk'le, hk'win, _⟩
          exact winWithin_mono hk'win hk'le
        refine ⟨d + 1, Nat.le_refl _, WinWithin.andAll hall, ?_⟩
        omega

/-- Corollary: An OR-root can NEVER win at an even budget without already winning at `d - 1`. -/
theorem or_win_even_reduces {S : Type} {G : Game S} {s : S} {d : Nat}
    (hwin : WinWithin G .OR s d) (heven : d % 2 = 0) :
    WinWithin G .OR s (d - 1) := by
  rcases winWithin_implies_parity_bound hwin with ⟨k, hkle, hkwin, hkodd⟩
  have hlt : k ≤ d - 1 := by omega
  exact winWithin_mono hkwin hlt

/-- Corollary: An AND-root can NEVER win at an odd budget without already winning at `d - 1`. -/
theorem and_win_odd_reduces {S : Type} {G : Game S} {s : S} {d : Nat}
    (hwin : WinWithin G .AND s d) (hodd : d % 2 = 1) :
    WinWithin G .AND s (d - 1) := by
  rcases winWithin_implies_parity_bound hwin with ⟨k, hkle, hkwin, hkeven⟩
  have hlt : k ≤ d - 1 := by omega
  exact winWithin_mono hkwin hlt

/-- **Theorem 1a (General `h - 1` Dual-Certificate Shortest-Mate Soundness)** -/
theorem thm_shortest_dual_h_minus_1 {S : Type} {G : Game S} {t : Turn} {s : S} {h : Nat}
    (_hpos : h ≥ 1)
    (hmate : WinWithin G t s h)
    (href  : ¬ WinWithin G t s (h - 1)) :
    WinWithin G t s h ∧ ∀ k < h, ¬ WinWithin G t s k := by
  refine ⟨hmate, fun k hklt hkwin => href (winWithin_mono hkwin (by omega))⟩

/-- **Theorem 1b (OR-Root Parity `h - 2` Dual-Certificate Soundness)** -/
theorem thm_shortest_dual_or_h_minus_2 {S : Type} {G : Game S} {s : S} {h : Nat}
    (hodd : h % 2 = 1) (hge : h ≥ 3)
    (hmate : WinWithin G .OR s h)
    (href  : ¬ WinWithin G .OR s (h - 2)) :
    WinWithin G .OR s h ∧ ∀ k < h, ¬ WinWithin G .OR s k := by
  refine ⟨hmate, fun k hklt hkwin => ?_⟩
  have h_even_h1 : (h - 1) % 2 = 0 := by omega
  have hwin_h1 : WinWithin G .OR s (h - 1) := winWithin_mono hkwin (by omega)
  have hwin_h2 : WinWithin G .OR s (h - 2) := by
    have hred := or_win_even_reduces hwin_h1 h_even_h1
    have heq : h - 1 - 1 = h - 2 := by omega
    rw [heq] at hred
    exact hred
  exact href hwin_h2

/-- **Theorem 1c (AND-Root Parity `h - 2` Dual-Certificate Soundness)** -/
theorem thm_shortest_dual_and_h_minus_2 {S : Type} {G : Game S} {s : S} {h : Nat}
    (heven : h % 2 = 0) (hge : h ≥ 2)
    (hmate : WinWithin G .AND s h)
    (href  : ¬ WinWithin G .AND s (h - 2)) :
    WinWithin G .AND s h ∧ ∀ k < h, ¬ WinWithin G .AND s k := by
  refine ⟨hmate, fun k hklt hkwin => ?_⟩
  have h_odd_h1 : (h - 1) % 2 = 1 := by omega
  have hwin_h1 : WinWithin G .AND s (h - 1) := winWithin_mono hkwin (by omega)
  have hwin_h2 : WinWithin G .AND s (h - 2) := by
    have hred := and_win_odd_reduces hwin_h1 h_odd_h1
    have heq : h - 1 - 1 = h - 2 := by omega
    rw [heq] at hred
    exact hred
  exact href hwin_h2

/-- Trivial base case: OR-root `h = 1` is automatically shortest. -/
theorem thm_or_1_auto_shortest {S : Type} {G : Game S} {s : S}
    (_hmate : WinWithin G .OR s 1) :
    ∀ k < 1, ¬ WinWithin G .OR s k := by
  intro k hklt hkwin
  have hk0 : k = 0 := by omega
  subst hk0
  cases hkwin

/-!
  ==============================================================================
  SECTION 2: Positional No-Mate Soundness & Collapse Lemma (`nomate_normalizer.py`)
  ==============================================================================
-/

/-- A positional no-mate invariant (`positional.nomate.v1`). -/
structure PositionalNoMateCert {S : Type} (G : Game S) (InSet : Turn → S → Prop) : Prop where
  orClosed  : ∀ s, InSet .OR s → ∀ s', G.orStep s s' → InSet .AND s'
  andChoice : ∀ s, InSet .AND s → ∃ s', G.andStep s s' ∧ InSet .OR s'

/-- **Theorem 2a (Positional No-Mate Soundness)** -/
theorem thm_positional_nomate_sound {S : Type} {G : Game S} {InSet : Turn → S → Prop}
    (hcert : PositionalNoMateCert G InSet) :
    ∀ {t : Turn} {s : S} {d : Nat}, InSet t s → ¬ WinWithin G t s d := by
  intro t s d hin hwin
  induction hwin with
  | @mated s' _ hno =>
      rcases hcert.andChoice s' hin with ⟨s'', hstep, _⟩
      exact hno s'' hstep
  | @orMove s' s'' _ hstep _ ih =>
      exact ih (hcert.orClosed s' hin s'' hstep)
  | @andAll s' _ _ ih =>
      rcases hcert.andChoice s' hin with ⟨s'', hstep, hin''⟩
      exact ih s'' hstep hin''

/-- History-aware `UNBOUNDED_NO_MATE` proof tree. -/
inductive HistNoMateTree {S : Type} (G : Game S) : List (Turn × S) → Turn → S → Type where
  | repLeaf {anc t s} :
      (t, s) ∈ anc →
      HistNoMateTree G anc t s
  | orAll {anc s} :
      (∀ s', G.orStep s s' → HistNoMateTree G ((.OR, s) :: anc) .AND s') →
      HistNoMateTree G anc .OR s
  | andChoose {anc s s'} :
      G.andStep s s' →
      HistNoMateTree G ((.AND, s) :: anc) .OR s' →
      HistNoMateTree G anc .AND s

/-- Predicate: `(t, s)` appears as an expanded internal node in a proof tree. -/
inductive ExpandedIn {S : Type} {G : Game S} :
    ∀ {anc t₀ s₀}, HistNoMateTree G anc t₀ s₀ → Turn → S → Prop where
  | orHere {anc s f} :
      ExpandedIn (HistNoMateTree.orAll (anc := anc) (s := s) f) .OR s
  | orChild {anc s f s'} (hs' : G.orStep s s') {t q} :
      ExpandedIn (f s' hs') t q →
      ExpandedIn (HistNoMateTree.orAll (anc := anc) (s := s) f) t q
  | andHere {anc s s' hs' sub} :
      ExpandedIn (HistNoMateTree.andChoose (anc := anc) (s := s) (s' := s') hs' sub) .AND s
  | andChild {anc s s' hs' sub} {t q} :
      ExpandedIn sub t q →
      ExpandedIn (HistNoMateTree.andChoose (anc := anc) (s := s) (s' := s') hs' sub) t q

theorem collapse_step {S : Type} {G : Game S} {t₀ : Turn} {s₀ : S}
    (T : HistNoMateTree G [] t₀ s₀) :
    ∀ {anc t s} (sub : HistNoMateTree G anc t s),
      (∀ p ∈ anc, ExpandedIn T p.1 p.2) →
      (∀ (p : Turn × S), ExpandedIn sub p.1 p.2 → ExpandedIn T p.1 p.2) →
      ExpandedIn T t s := by
  intro anc t s sub hanc hsub
  cases sub with
  | repLeaf hmem => exact hanc (t, s) hmem
  | orAll f => exact hsub (Turn.OR, s) ExpandedIn.orHere
  | andChoose hs' ch => exact hsub (Turn.AND, s) ExpandedIn.andHere

theorem collapse_closure {S : Type} {G : Game S} {t₀ : Turn} {s₀ : S}
    (T : HistNoMateTree G [] t₀ s₀) :
    ∀ {anc t s} (sub : HistNoMateTree G anc t s),
      (∀ p ∈ anc, ExpandedIn T p.1 p.2) →
      (∀ (p : Turn × S), ExpandedIn sub p.1 p.2 → ExpandedIn T p.1 p.2) →
      (∀ u, ExpandedIn sub .OR u → ∀ u', G.orStep u u' → ExpandedIn T .AND u') ∧
      (∀ u, ExpandedIn sub .AND u → ∃ u', G.andStep u u' ∧ ExpandedIn T .OR u') := by
  intro anc t s sub hanc hsub
  induction sub with
  | repLeaf _ =>
      constructor
      · intro _ h _ _; cases h
      · intro _ h; cases h
  | @orAll anc s f ih =>
      have hanc' : ∀ p ∈ ((Turn.OR, s) :: anc), ExpandedIn T p.1 p.2 := by
        intro p hp
        cases hp with
        | head => exact hsub (Turn.OR, s) ExpandedIn.orHere
        | tail _ htl => exact hanc p htl
      constructor
      · intro u hu u' hu'
        cases hu with
        | orHere =>
            exact collapse_step T (f u' hu') hanc' (fun p hp => hsub p (ExpandedIn.orChild hu' hp))
        | orChild hs' hchild =>
            exact (ih _ hs' hanc' (fun p hp => hsub p (ExpandedIn.orChild hs' hp))).1 u hchild u' hu'
      · intro u hu
        cases hu with
        | orChild hs' hchild =>
            exact (ih _ hs' hanc' (fun p hp => hsub p (ExpandedIn.orChild hs' hp))).2 u hchild
  | @andChoose anc s s' hs' ch ih =>
      have hanc' : ∀ p ∈ ((Turn.AND, s) :: anc), ExpandedIn T p.1 p.2 := by
        intro p hp
        cases hp with
        | head => exact hsub (Turn.AND, s) ExpandedIn.andHere
        | tail _ htl => exact hanc p htl
      constructor
      · intro u hu u' hu'
        cases hu with
        | andChild hchild =>
            exact (ih hanc' (fun p hp => hsub p (ExpandedIn.andChild hp))).1 u hchild u' hu'
      · intro u hu
        cases hu with
        | andHere =>
            refine ⟨s', hs', collapse_step T ch hanc' (fun p hp => hsub p (ExpandedIn.andChild hp))⟩
        | andChild hchild =>
            exact (ih hanc' (fun p hp => hsub p (ExpandedIn.andChild hp))).2 u hchild

/-- **Theorem 2b (Collapse Lemma — `nomate_normalizer.py` Soundness)** -/
theorem thm_collapse_tree_to_positional {S : Type} {G : Game S} {t₀ : Turn} {s₀ : S}
    (T : HistNoMateTree G [] t₀ s₀) :
    PositionalNoMateCert G (ExpandedIn T) ∧ ExpandedIn T t₀ s₀ ∧ (∀ d, ¬ WinWithin G t₀ s₀ d) := by
  have hanc0 : ∀ p ∈ ([] : List (Turn × S)), ExpandedIn T p.1 p.2 := by
    intro p hp; cases hp
  have hsub0 : ∀ (p : Turn × S), ExpandedIn T p.1 p.2 → ExpandedIn T p.1 p.2 := fun _ h => h
  have hcl := collapse_closure T T hanc0 hsub0
  have hcert : PositionalNoMateCert G (ExpandedIn T) := ⟨hcl.1, hcl.2⟩
  have hroot : ExpandedIn T t₀ s₀ := collapse_step T T hanc0 hsub0
  exact ⟨hcert, hroot, fun _ => thm_positional_nomate_sound hcert hroot⟩

/-!
  ==============================================================================
  SECTION 3: Acyclic DAG Mate Verification Soundness (Stage 2B / 2C DAG Verifier)
  ==============================================================================
-/

/-- Abstract DAG mate certificate with explicit node rank (upper-bound height). -/
structure DagMateCert {S : Type} (G : Game S) (V : Type) where
  turn  : V → Turn
  state : V → S
  rank  : V → Nat
  valid : ∀ v : V,
    match turn v with
    | .OR  =>
        ∃ w : V,
          turn w = .AND ∧
          G.orStep (state v) (state w) ∧
          rank w < rank v
    | .AND =>
        (∀ s', ¬ G.andStep (state v) s') ∨
        (∀ s', G.andStep (state v) s' →
          ∃ w : V,
            turn w = .OR ∧
            state w = s' ∧
            rank w < rank v)

/-- **Theorem 3 (Acyclic DAG Mate Verification Soundness)** -/
theorem thm_dag_mate_sound {S V : Type} {G : Game S} (D : DagMateCert G V) :
    ∀ (r : Nat) (v : V), D.rank v ≤ r → WinWithin G (D.turn v) (D.state v) r := by
  intro r
  induction r with
  | zero =>
      intro v hr
      have hrv : D.rank v = 0 := Nat.eq_zero_of_le_zero hr
      have hv := D.valid v
      cases ht : D.turn v with
      | OR =>
          rw [ht] at hv
          rcases hv with ⟨w, _, _, hlt⟩
          omega
      | AND =>
          rw [ht] at hv
          rcases hv with hno | hall
          · exact WinWithin.mated hno
          · have hno : ∀ s', ¬ G.andStep (D.state v) s' := by
              intro s' hs'
              rcases hall s' hs' with ⟨w, _, _, hlt⟩
              omega
            exact WinWithin.mated hno
  | succ r' ih =>
      intro v hr
      have hv := D.valid v
      cases ht : D.turn v with
      | OR =>
          rw [ht] at hv
          rcases hv with ⟨w, htw, hstep, hlt⟩
          have hw : WinWithin G (D.turn w) (D.state w) r' := ih w (by omega)
          rw [htw] at hw
          exact WinWithin.orMove hstep hw
      | AND =>
          rw [ht] at hv
          rcases hv with hno | hall
          · exact WinWithin.mated hno
          · refine WinWithin.andAll (fun s' hs' => ?_)
            rcases hall s' hs' with ⟨w, htw, hsw, hlt⟩
            have hw : WinWithin G (D.turn w) (D.state w) r' := ih w (by omega)
            rw [htw, hsw] at hw
            exact hw

/-!
  ==============================================================================
  SECTION 4: Abstract Hand-Monotone `inferior_hand` Root Soundness (TASK-15/24)
  ==============================================================================
-/

/-- 1-step hand-monotonicity condition for dominance preorder `le` (`p ≼ q`). -/
structure HandMonotone {S : Type} (G : Game S) (le : S → S → Prop) : Prop where
  orLift  : ∀ {p q p'}, le p q → G.orStep p p' → ∃ q', G.orStep q q' ∧ le p' q'
  andDrop : ∀ {p q q'}, le p q → G.andStep q q' → ∃ p', G.andStep p p' ∧ le p' q'

/-- **Theorem 4a (Hand-Monotonicity of `WinWithin`)** -/
theorem thm_hand_monotone_win {S : Type} {G : Game S} {le : S → S → Prop}
    (hm : HandMonotone G le) :
    ∀ {t : Turn} {p q : S} {d : Nat}, le p q → WinWithin G t p d → WinWithin G t q d := by
  intro t p q d hle hwin
  induction hwin generalizing q with
  | @mated p' d' hno =>
      refine WinWithin.mated (fun q' hq' => ?_)
      rcases hm.andDrop hle hq' with ⟨p'', hp'', _⟩
      exact hno p'' hp''
  | @orMove p' p'' d' hstep _ ih =>
      rcases hm.orLift hle hstep with ⟨q'', hq'', hle''⟩
      exact WinWithin.orMove hq'' (ih hle'')
  | @andAll p' d' _ ih =>
      refine WinWithin.andAll (fun q'' hq'' => ?_)
      rcases hm.andDrop hle hq'' with ⟨p'', hp'', hle''⟩
      exact ih p'' hp'' hle''

/-- `WinAvoidingRoot`: Attacker wins while forbidding inferior-hand visits `q ≼ rootS`. -/
inductive WinAvoidingRoot {S : Type} (G : Game S) (le : S → S → Prop) (rootT : Turn) (rootS : S) :
    Turn → S → Nat → Prop where
  | mated {s d} :
      (∀ s', ¬ G.andStep s s') →
      WinAvoidingRoot G le rootT rootS .AND s d
  | orMove {s s' d} :
      G.orStep s s' →
      ¬ (Turn.AND = rootT ∧ le s' rootS) →
      WinAvoidingRoot G le rootT rootS .AND s' d →
      WinAvoidingRoot G le rootT rootS .OR s (d + 1)
  | andAll {s d} :
      (∀ s', G.andStep s s' → ¬ (Turn.OR = rootT ∧ le s' rootS)) →
      (∀ s', G.andStep s s' → WinAvoidingRoot G le rootT rootS .OR s' d) →
      WinAvoidingRoot G le rootT rootS .AND s (d + 1)

theorem winWithin_minimal_avoids_inferior {S : Type} {G : Game S} {le : S → S → Prop}
    (hm : HandMonotone G le) {rootT : Turn} {rootS : S} {dMin : Nat}
    (hmin : ∀ d' < dMin, ¬ WinWithin G rootT rootS d') :
    ∀ {t : Turn} {s : S} {d : Nat},
      d ≤ dMin →
      WinWithin G t s d →
      WinAvoidingRoot G le rootT rootS t s d := by
  intro t s d hd hwin
  induction hwin with
  | mated hno =>
      exact WinAvoidingRoot.mated hno
  | @orMove s s' d' hstep hsub ih =>
      have hnot : ¬ (Turn.AND = rootT ∧ le s' rootS) := by
        rintro ⟨hteq, hle⟩
        subst hteq
        have hroot_short : WinWithin G .AND rootS d' := thm_hand_monotone_win hm hle hsub
        exact hmin d' (by omega) hroot_short
      exact WinAvoidingRoot.orMove hstep hnot (ih (by omega))
  | @andAll s d' hsub ih =>
      refine WinAvoidingRoot.andAll (fun s' hs' => ?_) (fun s' hs' => ih s' hs' (by omega))
      rintro ⟨hteq, hle⟩
      subst hteq
      have hroot_short : WinWithin G .OR rootS d' := thm_hand_monotone_win hm hle (hsub s' hs')
      exact hmin d' (by omega) hroot_short

/-- **Theorem 4b (Abstract `inferior_hand` Empty-History Root Soundness)** -/
theorem thm_inferior_hand_empty_root_sound {S : Type} {G : Game S} {le : S → S → Prop}
    (hm : HandMonotone G le) {rootT : Turn} {rootS : S} :
    (∃ d, WinWithin G rootT rootS d) →
    ∃ (dMin : Nat), WinAvoidingRoot G le rootT rootS rootT rootS dMin := by
  rintro ⟨d, hwin⟩
  have hex_min : ∀ n, WinWithin G rootT rootS n →
      ∃ dMin ≤ n, WinWithin G rootT rootS dMin ∧ ∀ d' < dMin, ¬ WinWithin G rootT rootS d' := by
    intro n
    induction n using Nat.strongRecOn with
    | ind n ih =>
        intro hn
        by_cases hlt : ∃ d' < n, WinWithin G rootT rootS d'
        · rcases hlt with ⟨d', hd'lt, hd'win⟩
          rcases ih d' hd'lt hd'win with ⟨dMin, hdMinle, hwinMin, hmin⟩
          exact ⟨dMin, Nat.le_trans hdMinle (Nat.le_of_lt hd'lt), hwinMin, hmin⟩
        · refine ⟨n, Nat.le_refl _, hn, fun d' hd'lt hd'win => hlt ⟨d', hd'lt, hd'win⟩⟩
  rcases hex_min d hwin with ⟨dMin, _, hwinMin, hmin⟩
  exact ⟨dMin, winWithin_minimal_avoids_inferior hm hmin (Nat.le_refl _) hwinMin⟩

/-!
  ==============================================================================
  SECTION 5: Stage 2D Finite Lower-Bound DAG Soundness & SatBound Option 1
             (`stage2d_lb_verifier.py`, TASK-19 / TASK-21 / TASK-25)
  ==============================================================================
-/

/--
  Abstract acyclic DAG certificate for `VALUE_LOWER_BOUND` (`¬ WinWithin G t s rem`).
  Encodes Stage 2B/2D SatBound Option 1 (`9dd7799`):
  - At `OR` with `rem = 0`: attacker cannot win in 0 plies (`bound_exhausted` leaf).
  - At `OR` with `rem = r + 1`: EVERY legal attacker check `s -> s'` must map to a child
    `w` with `turn w = AND`, `state w = s'`, and `rem w ≥ r` (strictly smaller depth `r < r + 1`).
  - At `AND` with `rem = 0`: SatBound Option 1 requires `¬IsMated` (`∃ s', G.andStep s s'`).
  - At `AND` with `rem = r + 1`: there exists a legal defender evasion `s -> s'` mapping to
    a child `w` with `turn w = OR`, `state w = s'`, and `rem w ≥ r`.
  Note: DAG sharing is sound because `rem` strictly decreases along every verified edge
  (`r < r + 1`), preventing cycles and circular justification.
-/
structure DagLowerBoundCert {S : Type} (G : Game S) (V : Type) where
  turn  : V → Turn
  state : V → S
  rem   : V → Nat
  valid : ∀ v : V,
    match turn v, rem v with
    | .OR,  0     => True
    | .OR,  r + 1 =>
        ∀ s', G.orStep (state v) s' →
          ∃ w : V, turn w = .AND ∧ state w = s' ∧ rem w ≥ r
    | .AND, 0     =>
        ∃ s', G.andStep (state v) s'   -- SatBound Option 1: ¬IsMated
    | .AND, r + 1 =>
        ∃ w : V, turn w = .OR ∧ G.andStep (state v) (state w) ∧ rem w ≥ r

/-- **Theorem 5a (Stage 2D Finite Lower-Bound DAG Soundness)**:
    Every node `v` in a valid `DagLowerBoundCert` proves `¬ WinWithin G (turn v) (state v) d`
    for all `d ≤ rem v`. -/
theorem thm_dag_lb_sound {S V : Type} {G : Game S} (L : DagLowerBoundCert G V) :
    ∀ (d : Nat) (v : V), d ≤ L.rem v → ¬ WinWithin G (L.turn v) (L.state v) d := by
  intro d
  induction d with
  | zero =>
      intro v _ hwin
      have hv := L.valid v
      cases ht : L.turn v with
      | OR =>
          rw [ht] at hwin
          cases hwin
      | AND =>
          rw [ht] at hwin
          cases hwin with
          | mated hno =>
              cases hr : L.rem v with
              | zero =>
                  rw [ht, hr] at hv
                  rcases hv with ⟨s', hs'⟩
                  exact hno s' hs'
              | succ r' =>
                  rw [ht, hr] at hv
                  rcases hv with ⟨w, _, hstep, _⟩
                  exact hno (L.state w) hstep
  | succ d' ih =>
      intro v hle hwin
      have hv := L.valid v
      cases hr : L.rem v with
      | zero => omega
      | succ r' =>
          have hdle : d' ≤ r' := by omega
          cases ht : L.turn v with
          | OR =>
              rw [ht, hr] at hv
              rw [ht] at hwin
              cases hwin with
              | orMove hstep hsub =>
                  rcases hv _ hstep with ⟨w, htw, hsw, hremw⟩
                  have hnot := ih w (Nat.le_trans hdle hremw)
                  rw [htw, hsw] at hnot
                  exact hnot hsub
          | AND =>
              rw [ht, hr] at hv
              rw [ht] at hwin
              rcases hv with ⟨w, htw, hstep, hremw⟩
              cases hwin with
              | mated hno =>
                  exact hno (L.state w) hstep
              | andAll hall =>
                  have hnot := ih w (Nat.le_trans hdle hremw)
                  rw [htw] at hnot
                  exact hnot (hall (L.state w) hstep)

/-- **Theorem 5b (SatBound Option 1 Rejection of Mated `bound_exhausted` Leaf)**:
    If `(AND, s)` has zero legal evasions (`IsMated`), then no valid `DagLowerBoundCert`
    can contain a node at `(AND, s)` with ANY remaining bound (including `rem = 0`). -/
theorem thm_satbound_option1_rejects_mated {S V : Type} {G : Game S}
    (L : DagLowerBoundCert G V) {v : V}
    (ht : L.turn v = .AND) (hmated : ∀ s', ¬ G.andStep (L.state v) s') :
    False := by
  have hnot := thm_dag_lb_sound L 0 v (Nat.zero_le _)
  rw [ht] at hnot
  exact hnot (WinWithin.mated hmated)

/-!
  ==============================================================================
  SECTION 6: Stage 2D UB + LB Composition & Contract-Matching Soundness (TASK-21)
  ==============================================================================
-/

/-- **Theorem 6a (Stage 2D UB + LB Composition Soundness — OR-Root Parity `ub - 2`)**:
    On the SAME contract `(G, .OR, s)`, a valid `DagMateCert` with root `u` (`rank u = ub`,
    odd `ub ≥ 3`) composed with a valid `DagLowerBoundCert` with root `l` (`rem l ≥ ub - 2`)
    proves exact shortest mate ply `ub`. -/
theorem thm_stage2d_composition_or_sound {S V₁ V₂ : Type} {G : Game S}
    (D : DagMateCert G V₁) (L : DagLowerBoundCert G V₂)
    {u : V₁} {l : V₂} {s : S} {ub : Nat}
    (hodd : ub % 2 = 1) (hge : ub ≥ 3)
    (hD_t : D.turn u = .OR) (hD_s : D.state u = s) (hD_r : D.rank u ≤ ub)
    (hL_t : L.turn l = .OR) (hL_s : L.state l = s) (hL_r : ub - 2 ≤ L.rem l) :
    WinWithin G .OR s ub ∧ ∀ k < ub, ¬ WinWithin G .OR s k := by
  have hmate : WinWithin G .OR s ub := by
    have h := thm_dag_mate_sound D ub u hD_r
    rw [hD_t, hD_s] at h
    exact h
  have href : ¬ WinWithin G .OR s (ub - 2) := by
    have h := thm_dag_lb_sound L (ub - 2) l hL_r
    rw [hL_t, hL_s] at h
    exact h
  exact thm_shortest_dual_or_h_minus_2 hodd hge hmate href

/-- **Theorem 6b (Stage 2D UB/LB Contradiction Impossibility)**:
    On the SAME contract `(G, t, s)`, a valid `DagMateCert` claiming `ub` and a valid
    `DagLowerBoundCert` claiming `lb ≥ ub` are logically impossible (`False`). -/
theorem thm_stage2d_ub_lb_contradiction_impossible {S V₁ V₂ : Type} {G : Game S}
    (D : DagMateCert G V₁) (L : DagLowerBoundCert G V₂)
    {u : V₁} {l : V₂} {t : Turn} {s : S} {ub : Nat}
    (hD_t : D.turn u = t) (hD_s : D.state u = s) (hD_r : D.rank u ≤ ub)
    (hL_t : L.turn l = t) (hL_s : L.state l = s) (hL_r : ub ≤ L.rem l) :
    False := by
  have hmate : WinWithin G t s ub := by
    have h := thm_dag_mate_sound D ub u hD_r
    rw [hD_t, hD_s] at h
    exact h
  have href : ¬ WinWithin G t s ub := by
    have h := thm_dag_lb_sound L ub l hL_r
    rw [hL_t, hL_s] at h
    exact h
  exact href hmate

/-!
  ==============================================================================
  SECTION 7: Mudaai Sequential Safe Reduction & Non-Confluence (TASK-22 / GMN-01 TASK-46..48)
  ==============================================================================
-/

/-- Two games are win-equivalent at `(t, s)` if they agree on `WinWithin` at every depth `d`. -/
def WinEquivAt {S : Type} (G₁ G₂ : Game S) (t : Turn) (s : S) : Prop :=
  ∀ d : Nat, WinWithin G₁ t s d ↔ WinWithin G₂ t s d

/-- Remove a single defender edge `(u, v)` from `G`. -/
def dropAndEdge {S : Type} (G : Game S) (u v : S) : Game S where
  orStep  := G.orStep
  andStep := fun a b => G.andStep a b ∧ ¬ (a = u ∧ b = v)

/-- A 1-step safe reduction drops a defender edge `(u, v)` while preserving `WinEquivAt` at `(t₀, s₀)`. -/
def SafeOneStep {S : Type} (t₀ : Turn) (s₀ : S) (G G' : Game S) : Prop :=
  (∃ u v, G' = dropAndEdge G u v) ∧ WinEquivAt G G' t₀ s₀

/-- Reflexive-transitive closure: sequential safe reduction `G ⇒* G'`. -/
inductive SeqSafeRed {S : Type} (t₀ : Turn) (s₀ : S) : Game S → Game S → Prop where
  | refl (G) : SeqSafeRed t₀ s₀ G G
  | step {G₁ G₂ G₃} :
      SafeOneStep t₀ s₀ G₁ G₂ →
      SeqSafeRed t₀ s₀ G₂ G₃ →
      SeqSafeRed t₀ s₀ G₁ G₃

/-- **Theorem 7a (Sequential Safe Reduction Preserves Exact Mate Depth)**:
    Any finite sequence of safe reductions preserves `WinWithin` at every depth `d`. -/
theorem thm_seq_safe_reduction_preserves_win {S : Type} {t₀ : Turn} {s₀ : S} {G G' : Game S}
    (hred : SeqSafeRed t₀ s₀ G G') :
    WinEquivAt G G' t₀ s₀ := by
  induction hred with
  | refl _ =>
      intro d
      exact Iff.rfl
  | step h1 _ ih =>
      intro d
      exact (h1.2 d).trans (ih d)

/-- Concrete 3-state counterexample (`S = Fin 3`: root=0, escape1=1, escape2=2) showing that
    two individually safe interposition drops cannot both be dropped simultaneously!
    - At `AND` state `0`, defender has TWO legal evasions: `0 -> 1` and `0 -> 2`.
    - Neither `1` nor `2` has any attacker checking move (`orStep = False`), so defender
      avoids mate via `0 -> 1` OR via `0 -> 2`.
    - Dropping `0 -> 1` alone is SAFE (`0 -> 2` still escapes!).
    - Dropping `0 -> 2` alone is SAFE (`0 -> 1` still escapes!).
    - Dropping BOTH `0 -> 1` and `0 -> 2` is UNSAFE (state `0` becomes immediately mated at `d = 0`!).
    Therefore: Maximal Safe Reduction is NON-UNIQUE (non-confluent), and NO Greatest Safe
    Reduction exists! -/
private def ceMudaaiGame : Game (Fin 3) where
  orStep  := fun _ _ => False
  andStep := fun a b => a = 0 ∧ (b = 1 ∨ b = 2)

/-- **Theorem 7b (Non-Confluence & Non-Existence of Greatest Safe Reduction)**:
    In `ceMudaaiGame`, dropping edge `(0,1)` is safe, dropping edge `(0,2)` is safe,
    yet dropping both `(0,1)` and `(0,2)` violates `WinEquivAt` (turns no-mate into 0-ply mate). -/
theorem thm_mudaai_non_confluent_and_no_greatest :
    let G0  := ceMudaaiGame
    let G1  := dropAndEdge G0 0 1
    let G2  := dropAndEdge G0 0 2
    let G12 := dropAndEdge G1 0 2
    SafeOneStep .AND 0 G0 G1 ∧
    SafeOneStep .AND 0 G0 G2 ∧
    ¬ WinEquivAt G0 G12 .AND 0 := by
  dsimp only
  have hno_G0 : ∀ d, ¬ WinWithin ceMudaaiGame .AND 0 d := by
    intro d hwin
    cases hwin with
    | mated hno => exact hno 1 ⟨rfl, Or.inl rfl⟩
    | andAll hall =>
        have h1 := hall 1 ⟨rfl, Or.inl rfl⟩
        cases h1 with
        | orMove hst _ => exact hst
  have hno_G1 : ∀ d, ¬ WinWithin (dropAndEdge ceMudaaiGame 0 1) .AND 0 d := by
    intro d hwin
    cases hwin with
    | mated hno =>
        exact hno 2 ⟨⟨rfl, Or.inr rfl⟩, by intro h; exact absurd h.2 (by decide)⟩
    | andAll hall =>
        have h2 := hall 2 ⟨⟨rfl, Or.inr rfl⟩, by intro h; exact absurd h.2 (by decide)⟩
        cases h2 with
        | orMove hst _ => exact hst
  have hno_G2 : ∀ d, ¬ WinWithin (dropAndEdge ceMudaaiGame 0 2) .AND 0 d := by
    intro d hwin
    cases hwin with
    | mated hno =>
        exact hno 1 ⟨⟨rfl, Or.inl rfl⟩, by intro h; exact absurd h.2 (by decide)⟩
    | andAll hall =>
        have h1 := hall 1 ⟨⟨rfl, Or.inl rfl⟩, by intro h; exact absurd h.2 (by decide)⟩
        cases h1 with
        | orMove hst _ => exact hst
  refine ⟨⟨⟨0, 1, rfl⟩, fun d => ⟨fun h => False.elim (hno_G0 d h), fun h => False.elim (hno_G1 d h)⟩⟩,
          ⟨⟨0, 2, rfl⟩, fun d => ⟨fun h => False.elim (hno_G0 d h), fun h => False.elim (hno_G2 d h)⟩⟩,
          ?_⟩
  intro heq
  have hwin12 : WinWithin (dropAndEdge (dropAndEdge ceMudaaiGame 0 1) 0 2) .AND 0 0 := by
    refine WinWithin.mated (fun s' hs' => ?_)
    rcases hs' with ⟨⟨⟨_, h12⟩, hne1⟩, hne2⟩
    rcases h12 with rfl | rfl
    · exact hne1 ⟨rfl, rfl⟩
    · exact hne2 ⟨rfl, rfl⟩
  exact hno_G0 0 ((heq 0).2 hwin12)

/-!
  ==============================================================================
  SECTION 8: Sakui Certification — Grade A Mainline vs Grade B Variation-Cook
             Separation (`mudaai_sakui_oracle.py`, TASK-22 / GMN-01 TASK-49..50)
  ==============================================================================
-/

/-- Grade A (root/mainline uniqueness): at OR state `s` within budget `d + 1`, there is a
    UNIQUE attacker checking move `s -> s'` that wins within `d`. -/
def GradeACookFree {S : Type} (G : Game S) (s : S) (d : Nat) : Prop :=
  ∃ s', G.orStep s s' ∧ WinWithin G .AND s' d ∧
    ∀ s'', G.orStep s s'' → WinWithin G .AND s'' d → s'' = s'

/-- Grade B (recursive variation-cook freedom across ALL defender evasions):
    every OR node reachable along any defender response has a unique winning attacker move. -/
inductive GradeBCookFree {S : Type} (G : Game S) : Turn → S → Nat → Prop where
  | mated {s d} :
      (∀ s', ¬ G.andStep s s') →
      GradeBCookFree G .AND s d
  | orUnique {s s' d} :
      G.orStep s s' →
      GradeBCookFree G .AND s' d →
      (∀ s'', G.orStep s s'' → WinWithin G .AND s'' d → s'' = s') →
      GradeBCookFree G .OR s (d + 1)
  | andAll {s d} :
      (∀ s', G.andStep s s' → GradeBCookFree G .OR s' d) →
      GradeBCookFree G .AND s (d + 1)

/-- Helper: every `GradeBCookFree` witness implies `WinWithin`. -/
theorem gradeB_implies_winWithin {S : Type} {G : Game S} {t : Turn} {s : S} {d : Nat}
    (hb : GradeBCookFree G t s d) : WinWithin G t s d := by
  induction hb with
  | mated hno => exact WinWithin.mated hno
  | orUnique hstep _ _ ih => exact WinWithin.orMove hstep ih
  | andAll _ ih => exact WinWithin.andAll ih

/-- **Theorem 8a (`GradeBCookFree → GradeACookFree`)**:
    Variation-cook-free certification strictly implies root/mainline cook-freedom. -/
theorem thm_gradeB_implies_gradeA {S : Type} {G : Game S} {s : S} {d : Nat}
    (hb : GradeBCookFree G .OR s (d + 1)) : GradeACookFree G s d := by
  cases hb with
  | orUnique hstep hsub huniq =>
      exact ⟨_, hstep, gradeB_implies_winWithin hsub, huniq⟩

/-- Concrete 5-state game (`Fin 5`) where Grade A holds at the root (unique 1st move `0 -> 1`),
    defender responds `1 -> 2`, and at `2` attacker has TWO distinct 1-ply mates (`2 -> 3` and
    `2 -> 4`), so Grade B FAILS (variation cook)! -/
private def ceVarCookGame : Game (Fin 5) where
  orStep  := fun a b => (a = 0 ∧ b = 1) ∨ (a = 2 ∧ (b = 3 ∨ b = 4))
  andStep := fun a b => a = 1 ∧ b = 2

/-- **Theorem 8b (Strict Separation of Grade A and Grade B — Variation-Cook Witness)**:
    In `ceVarCookGame`, `GradeACookFree` holds at `(OR, 0, d=2)` (3-ply mate with unique 1st move),
    yet `¬ GradeBCookFree` at `(OR, 0, 3)` due to the variation cook at state `2`. -/
theorem thm_gradeA_not_implies_gradeB :
    GradeACookFree ceVarCookGame 0 2 ∧ ¬ GradeBCookFree ceVarCookGame .OR 0 3 := by
  have hm3 : WinWithin ceVarCookGame .AND 3 0 :=
    WinWithin.mated (fun s' hs' => absurd hs'.1 (by decide))
  have hm4 : WinWithin ceVarCookGame .AND 4 0 :=
    WinWithin.mated (fun s' hs' => absurd hs'.1 (by decide))
  have hw2 : WinWithin ceVarCookGame .OR 2 1 :=
    WinWithin.orMove (Or.inr ⟨rfl, Or.inl rfl⟩) hm3
  have hw1 : WinWithin ceVarCookGame .AND 1 2 :=
    WinWithin.andAll (fun s' hs' => by
      rcases hs' with ⟨_, rfl⟩
      exact hw2)
  constructor
  · refine ⟨1, Or.inl ⟨rfl, rfl⟩, hw1, fun s'' hs'' _ => ?_⟩
    rcases hs'' with ⟨_, rfl⟩ | ⟨h02, _⟩
    · rfl
    · exact absurd h02 (by decide)
  · intro hb
    cases hb with
    | orUnique hstep hsub _ =>
        rcases hstep with ⟨_, rfl⟩ | ⟨h02, _⟩
        · cases hsub with
          | mated hno => exact hno 2 ⟨rfl, rfl⟩
          | andAll hall =>
              have hb2 := hall 2 ⟨rfl, rfl⟩
              cases hb2 with
              | orUnique hst2 _ huniq2 =>
                  have h3eq := huniq2 3 (Or.inr ⟨rfl, Or.inl rfl⟩) hm3
                  have h4eq := huniq2 4 (Or.inr ⟨rfl, Or.inr rfl⟩) hm4
                  have h34 : (3 : Fin 5) = 4 := h3eq.trans h4eq.symm
                  exact absurd h34 (by decide)
        · exact absurd h02 (by decide)

end OracleVerifierSoundness
